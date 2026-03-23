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