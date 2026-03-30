/**
 * @file    main.c
 * @brief   Bootloader main file.
 * @version	1.0.0
 * @date    20.03.2026
 * @author  Filip Radojevic
 */

/*******************************************************************************
 * Includes
 ******************************************************************************/
#include "LPC17xx.h"
#include "bl.h"
#include "bl_def.h"
#include "common.h"
#include "core_cm3.h"
#include "gpio.h"
#include "uart.h"
#include <string.h>

/*******************************************************************************
 * Defines
 ******************************************************************************/
#define APP_ADDRESS 0x00010000

#define BL_LOGGING_ENABLE 1 // Set to 0 to disable logging and LED indicators

#define BL_LOGGING_LED_RED_PIN 25
#define BL_LOGGING_LED_GREEN_PIN 26
#define BL_LOGGING_LED_PORT GPIO_HAL_INSTANCE_3
#define BL_LOGGING_UART_INSTANCE UART_HAL_INSTANCE_0
#define BL_LOGGING_UART_BAUDRATE 115200
#define BL_LOGGING_UART_TIMEOUT 100

#if BL_LOGGING_ENABLE

#define BL_LOG(msg) Bootloader_Logging_Message(msg)
#define BL_LED(pin) Bootloader_Logging_Led_Toggle(pin)
#define BL_PROGRESS_CB Bootloader_Copy_Progress
#define BL_UART_INIT() Bootloader_Logging_Init_Uart()
#define BL_UART_DEINIT() Bootloader_Logging_DeInit_Uart()
#define BL_LED_INIT() Bootloader_Logging_Init_Led()

#else

#define BL_LOG(msg) ((void)0)
#define BL_LED(pin) ((void)0)
#define BL_PROGRESS_CB NULL
#define BL_UART_INIT() ((void)0)
#define BL_UART_DEINIT() ((void)0)
#define BL_LED_INIT() ((void)0)

#endif

/*******************************************************************************
 * Typedefs
 ******************************************************************************/
typedef enum
{
	BL_STATE_CHECK_BOOT_REQUEST,
	BL_STATE_READ_BOOT_INFO,
	// BL_STATE_VERIFY_CRC,
	BL_STATE_COPY_UPDATE,
	BL_STATE_CLEAR_FLAG,
	BL_STATE_JUMP_TO_APP,
	BL_STATE_ERROR,
	BL_STATE_FAIL_COPY_UPDATE,
} bl_state_t;

typedef enum
{
	BL_LOGGING_SUCCESS = 0,
	BL_LOGGING_ERROR,
} bl_logging_status_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/
const uint32_t crc32_table[256] = {
	0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3,
	0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988, 0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
	0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
	0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
	0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172, 0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b,
	0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
	0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f,
	0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924, 0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
	0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
	0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
	0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e, 0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457,
	0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
	0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb,
	0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0, 0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
	0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
	0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
	0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a, 0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683,
	0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
	0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7,
	0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc, 0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
	0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
	0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
	0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236, 0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f,
	0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
	0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713,
	0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38, 0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
	0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
	0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
	0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2, 0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db,
	0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
	0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf,
	0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94, 0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d};

/*******************************************************************************
 * Functions Utilities
 ******************************************************************************/

/* Disable all NVIC interrupts and clear pending */
static void Bootloader_Disable_All_Irqs(void)
{
	for (int i = 0; i < 8; i++)
	{
		NVIC->ICER[i] = 0xFFFFFFFF; // disable all interrupts
		NVIC->ICPR[i] = 0xFFFFFFFF; // clear pending
	}
}

/* Disable SysTick */
static void Bootloader_Disable_SysTick(void)
{
	SysTick->CTRL = 0;
	SysTick->VAL = 0;
}

/* Function to jump to application */
void Bootloader_Jump_to_Application(void)
{
	uint32_t app_sp = *(uint32_t *)APP_ADDRESS;
	uint32_t app_reset = *(uint32_t *)(APP_ADDRESS + 4);
	void (*app_entry)(void) = (void (*)(void))app_reset;

	__disable_irq();
	Bootloader_Disable_All_Irqs();
	Bootloader_Disable_SysTick();

	SCB->VTOR = APP_ADDRESS;
	__DSB();
	__ISB();

	__set_MSP(app_sp);
	app_entry();

	while (1)
		;
}

#if BL_LOGGING_ENABLE

/* Initialize logging LED  3.25 -> Red, 3.26 -> Green */
bl_logging_status_t Bootloader_Logging_Init_Led(void)
{
	gpio_hal_cfg_type_t gpio_cfg;
	gpio_cfg.openDrain = GPIO_HAL_OPENDRAIN_NORMAL;
	gpio_cfg.pinMode = GPIO_HAL_PINMODE_PULLUP;
	gpio_cfg.pinDir = GPIO_HAL_OUTPUT;

	if (HAL_GPIO_Init(GPIO_HAL_INSTANCE_3, 25, &gpio_cfg) != lStatus_Success)
	{
		return BL_LOGGING_ERROR;
	}
	if (HAL_GPIO_Init(GPIO_HAL_INSTANCE_3, 26, &gpio_cfg) != lStatus_Success)
	{
		return BL_LOGGING_ERROR;
	}

	return BL_LOGGING_SUCCESS;
}

/* Bootloader logging LED toggle */
void Bootloader_Logging_Led_Toggle(uint8_t pinNum)
{
	HAL_GPIO_SetPinValue(BL_LOGGING_LED_PORT, pinNum,
						 !HAL_GPIO_GetPinValue(BL_LOGGING_LED_PORT, pinNum));
}

/* Progress callback for firmware copy */
void Bootloader_Copy_Progress(uint8_t is_error, const char *msg)
{
	if (is_error)
	{
		Bootloader_Logging_Led_Toggle(BL_LOGGING_LED_RED_PIN);
	}
	else
	{
		Bootloader_Logging_Led_Toggle(BL_LOGGING_LED_GREEN_PIN);
	}
	if (msg)
		Bootloader_Logging_Message(msg);
}

bl_logging_status_t Bootloader_Logging_Init_Uart(void)
{
	uart_hal_cfg_t uart_cfg_mp;
	uart_cfg_mp.baudrate = BL_LOGGING_UART_BAUDRATE;
	uart_cfg_mp.databits = UART_HAL_DATABIT_8;
	uart_cfg_mp.parity = UART_HAL_PARITY_NONE;
	uart_cfg_mp.stopbits = UART_HAL_STOPBIT_1;

	uart_hal_fifo_cfg_t uart_fifo_cfg_mp;
	HAL_UART_FIFOConfigStructInit(&uart_fifo_cfg_mp);

	HAL_UART_Init(BL_LOGGING_UART_INSTANCE, &uart_cfg_mp);
	HAL_UART_ConfigureFIFO(BL_LOGGING_UART_INSTANCE, &uart_fifo_cfg_mp);

	return BL_LOGGING_SUCCESS;
}

void Bootloader_Logging_DeInit_Uart(void)
{
	HAL_UART_DeInit(BL_LOGGING_UART_INSTANCE);
}

void Bootloader_Logging_Message(const char *msg)
{
	HAL_UART_Send(BL_LOGGING_UART_INSTANCE, (uint8_t *)msg, strlen(msg),
				  BL_LOGGING_UART_TIMEOUT);
}

#endif

void SystemClock_Init(void)
{
	/* Select IRC as clock source (safe starting point) */
	LPC_SC->CLKSRCSEL = 0x00;

	/* Disable PLL0 in case it was previously enabled */
	LPC_SC->PLL0CON = 0x00;
	LPC_SC->PLL0FEED = 0xAA;
	LPC_SC->PLL0FEED = 0x55;

	/* Enable main oscillator (12 MHz crystal) and wait for it to stabilize */
	LPC_SC->SCS = (1 << 5);
	while (!(LPC_SC->SCS & (1 << 6)))
		;

	/* Switch PLL0 input source to main oscillator */
	LPC_SC->CLKSRCSEL = 0x01;

	/* Configure PLL0
	 *   M = 25 (MSEL = 24), N = 3 (NSEL = 2)
	 *   Fcco = (2 * M * Fin) / N = (2 * 25 * 12MHz) / 3 = 200 MHz
	 *   CCLK = Fcco / CCLKCFG = 200 MHz / 2 = 100 MHz
	 */
	LPC_SC->PLL0CFG = (24) | (2 << 16);
	LPC_SC->PLL0FEED = 0xAA;
	LPC_SC->PLL0FEED = 0x55;

	/* Enable PLL0 */
	LPC_SC->PLL0CON = 0x01;
	LPC_SC->PLL0FEED = 0xAA;
	LPC_SC->PLL0FEED = 0x55;

	/* Set CPU clock divider (CCLK = Fcco / 2 = 100 MHz) */
	LPC_SC->CCLKCFG = 1;

	/* Wait for PLL0 to achieve lock */
	while (!(LPC_SC->PLL0STAT & (1 << 26)))
		;

	/* Connect PLL0 to the CPU clock */
	LPC_SC->PLL0CON = 0x03;
	LPC_SC->PLL0FEED = 0xAA;
	LPC_SC->PLL0FEED = 0x55;

	/* Update SystemCoreClock variable to reflect new frequency (100 MHz) */
	SystemCoreClockUpdate();
}

void BL_Delay(uint32_t ms)
{
	/* Simple busy-wait loop for delay (not accurate, but sufficient for logging) */
	for (volatile uint32_t i = 0; i < ms * 1000; i++)
		;
}

/*******************************************************************************
 * Code
 ******************************************************************************/

/* Bootloader main function */
int bootloader(void)
{
	/* Private Variables */
	bl_state_t state = BL_STATE_CHECK_BOOT_REQUEST;
	bl_boot_info_t info;
	bl_status_t bl_status;
	uint8_t retry_count;

	/* Initialize system clock and peripherals */
	SystemClock_Init();

	/* Short delay to allow peripherals to stabilize */
	BL_Delay(1000);

	BL_UART_INIT();
	BL_LED_INIT();
	BL_LOG("[BL] INIT: Initialization SUCCESSFUL, Bootloader started\r\n");

	/* Short delay to allow peripherals to stabilize */
	BL_Delay(5000);

	/* Main loop */
	while (1)
	{
		/* Main bootloader state machine */
		switch (state)
		{
		/* Check if boot request is present */
		case BL_STATE_CHECK_BOOT_REQUEST:
		{
			BL_LOG("[BL] STATE: Checking boot request...\r\n");

			if (!Bootloader_Check_Boot_Request())
			{
				BL_LOG("[BL] SUCCESSFUL: No boot request, jumping to app\r\n");
				BL_LED(BL_LOGGING_LED_GREEN_PIN);
				state = BL_STATE_JUMP_TO_APP;
			}
			else
			{
				BL_LOG("[BL] SUCCESSFUL: Boot request found\r\n");
				BL_LED(BL_LOGGING_LED_GREEN_PIN);
				state = BL_STATE_READ_BOOT_INFO;
			}
			break;
		}

		/* Read boot information */
		case BL_STATE_READ_BOOT_INFO:
		{
			BL_LOG("[BL] STATE: Reading boot info...\r\n");
			retry_count = 3;
			bl_status = BL_STATUS_ERROR;
			while (retry_count--)
			{
				if (Bootloader_Read_Boot_Info(&info) == BL_STATUS_SUCCESS)
				{
					BL_LOG("[BL] SUCCESSFUL: Boot info OK\r\n");
					BL_LED(BL_LOGGING_LED_GREEN_PIN);
					bl_status = BL_STATUS_SUCCESS;
					break;
				}
				else
				{
					BL_LOG("[BL] ERROR: Boot info read failed, retrying\r\n");
					BL_LED(BL_LOGGING_LED_RED_PIN);
				}
			}
			state = (bl_status == BL_STATUS_SUCCESS) ? BL_STATE_COPY_UPDATE
													 : BL_STATE_ERROR;
			break;
		}

		// case BL_STATE_VERIFY_CRC:
		// {
		// 	BL_LOG("[BL] STATE: Verifying CRC...\r\n");
		// 	retry_count = 3;
		// 	bl_status = BL_STATUS_ERROR;
		// 	bl_t bl;
		// 	bl.size_of_new_firmware = info.size_of_firmware;
		// 	uint32_t received_crc = (info.crc[0] << 24) | (info.crc[1] << 16) |
		// 							(info.crc[2] << 8) | info.crc[3];
		// 	while (retry_count--)
		// 	{
		// 		if (Bootloader_Verify_File_Crc(&bl, received_crc) == BL_STATUS_SUCCESS)
		// 		{
		// 			BL_LOG("[BL] SUCCESSFUL: CRC verification OK\r\n");
		// 			BL_LED(BL_LOGGING_LED_GREEN_PIN);
		// 			bl_status = BL_STATUS_SUCCESS;
		// 			break;
		// 		}
		// 		else
		// 		{
		// 			BL_LOG("[BL] ERROR: CRC verification failed, retrying\r\n");
		// 			BL_LED(BL_LOGGING_LED_RED_PIN);
		// 		}
		// 	}
		// 	state = (bl_status == BL_STATUS_SUCCESS) ? BL_STATE_COPY_UPDATE
		// 											 : BL_STATE_ERROR;
		// 	break;
		// }

		/* Copy Update Region to Program Region */
		case BL_STATE_COPY_UPDATE:
		{
			BL_LOG("[BL] STATE: Copying firmware...\r\n");

			retry_count = 3;
			bl_status = BL_STATUS_ERROR;

			while (retry_count--)
			{
				if (Bootloader_Copy_Update_To_Program(&info, BL_PROGRESS_CB) == BL_STATUS_SUCCESS)
				{
					BL_LOG("[BL] SUCCESSFUL: Firmware copy OK\r\n");
					BL_LED(BL_LOGGING_LED_GREEN_PIN);
					bl_status = BL_STATUS_SUCCESS;
					break;
				}
				else
				{
					BL_LOG("[BL] ERROR: Firmware copy failed, retrying\r\n");
					BL_LED(BL_LOGGING_LED_RED_PIN);
				}
			}
			state = (bl_status == BL_STATUS_SUCCESS) ? BL_STATE_CLEAR_FLAG : BL_STATE_FAIL_COPY_UPDATE;
			break;
		}

		/* Clear boot flag */
		case BL_STATE_CLEAR_FLAG:
		{
			BL_LOG("[BL] STATE: Clearing boot flag...\r\n");
			retry_count = 3;
			bl_status = BL_STATUS_ERROR;
			while (retry_count--)
			{
				if (Bootloader_Clear_Boot_Flag() == BL_STATUS_SUCCESS)
				{
					BL_LOG("[BL] SUCCESSFUL: Boot flag cleared\r\n");
					BL_LED(BL_LOGGING_LED_GREEN_PIN);
					bl_status = BL_STATUS_SUCCESS;
					break;
				}
				else
				{
					BL_LOG("[BL] ERROR: Clear boot flag failed, retrying\r\n");
					BL_LED(BL_LOGGING_LED_RED_PIN);
				}
			}
			state = (bl_status == BL_STATUS_SUCCESS) ? BL_STATE_JUMP_TO_APP : BL_STATE_ERROR;
			break;
		}

		/* Jump to application */
		case BL_STATE_JUMP_TO_APP:
		{
			BL_LOG("[BL] STATE: Jumping to application\r\n");
			BL_UART_DEINIT();

			__enable_irq();

			Bootloader_Jump_to_Application();
			break;
		}

		/* Bad code in UPDATE REGION - blink red then fallback */
		case BL_STATE_ERROR:
		{
			BL_LOG("[BL] ERROR: bad firmware, fallback\r\n");

			for (uint8_t i = 0; i < 10; i++)
			{
				BL_LED(BL_LOGGING_LED_RED_PIN);
			}

			Bootloader_Clear_Boot_Flag();
			BL_UART_DEINIT();

			__enable_irq();

			Bootloader_Jump_to_Application();
			break;
		}

		/* Failed to copy update - blink red then reset */
		case BL_STATE_FAIL_COPY_UPDATE:
		{
			BL_LOG("[BL] ERROR: FATAL ERROR, Copy Failed, RESET SYSTEM\r\n");

			for (uint8_t i = 0; i < 10; i++)
			{
				BL_LED(BL_LOGGING_LED_RED_PIN);
			}

			BL_UART_DEINIT();

			/* Enable interrupts before reset */
			__enable_irq();

			/* Reset the system */
			NVIC_SystemReset();
			break;
		}
		}
	}
}