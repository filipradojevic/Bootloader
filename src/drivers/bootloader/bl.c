/**
 * @file    bl.c
 * @brief   Bootloader driver.
 * @version	1.0.0
 * @date    20.03.2026
 * @author  Filip Radojevic
 * @brief   This is a bootloader utility file that contains the logic for
 * handling messages received via MAVLink FTP, writing firmware updates to
 * flash, and managing boot information. It implements a state machine to
 * process incoming data, verify CRCs, and perform necessary flash operations to
 * update the firmware. The bootloader also checks for boot requests and can
 * jump to the application if no update is needed.
 */

/*******************************************************************************
 * Includes
 ******************************************************************************/

#include "bl.h"
#include "LPC17xx.h"
#include "bl_def.h"
#include "core_cm3.h"
#include "core_cmFunc.h"
#include "core_cmInstr.h"
#include <string.h>

/*******************************************************************************
 * Defines
 ******************************************************************************/

/*******************************************************************************
 * Typedefs
 ******************************************************************************/

/*******************************************************************************
 * Variables
 ******************************************************************************/
extern const uint32_t crc32_table[256];

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static char *prvUint2Str(uint32_t val, char *buf);
static void prvLogUint(char *buf, const char *prefix, uint32_t val,
					   char suffix);

/*******************************************************************************
 * Code
 ******************************************************************************/

/* Lightweight uint32 to decimal string, returns pointer past last char */
static char *prvUint2Str(uint32_t val, char *buf)
{
	char tmp[10];
	int i = 0;

	if (val == 0)
	{
		*buf++ = '0';
		return buf;
	}
	while (val)
	{
		tmp[i++] = '0' + (val % 10);
		val /= 10;
	}
	while (i--)
		*buf++ = tmp[i];
	return buf;
}

/* Build "<prefix><uint><suffix>\r\n" into buf. suffix=0 means no suffix char */
static void prvLogUint(char *buf, const char *prefix, uint32_t val, char suffix)
{
	char *p = buf;
	while (*prefix)
		*p++ = *prefix++;
	p = prvUint2Str(val, p);
	if (suffix)
		*p++ = suffix;
	*p++ = '\r';
	*p++ = '\n';
	*p = '\0';
}

bl_status_t Bootloader_Read_Boot_Info(bl_boot_info_t *boot_info)
{
	/* Check for NULL pointer */
	if (boot_info == NULL)
	{
		return BL_STATUS_ERROR;
	}

	/* Read boot info from Flash SETTINGS region */
	memcpy(boot_info, (void *)START_ADDR_OF_SETTINGS_REGION,
		   sizeof(bl_boot_info_t));

	/* Check Flag */
	if (!(boot_info->boot_flags & BL_FLAG_VALID_FILE_IN_UPDATE_REGION))
	{
		return BL_STATUS_ERROR;
	}

	return BL_STATUS_SUCCESS;
}

bl_status_t Bootloader_Clear_Boot_Info(void)
{
	/* Erase SETTINGS sector */
	iap_hal_sector_num_t settings_sector =
		HAL_IAP_GetSectorNumber(START_ADDR_OF_SETTINGS_REGION);

	if (HAL_IAP_PrepareSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS)
	{
		return BL_STATUS_ERROR;
	}

	if (HAL_IAP_EraseSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS)
	{
		return BL_STATUS_ERROR;
	}

	return BL_STATUS_SUCCESS;
}

bl_status_t Bootloader_Copy_Update_To_Program(bl_boot_info_t *boot_info,
											  bl_progress_cb_t progress_cb)
{
	if (boot_info == NULL || boot_info->size_of_firmware == 0 ||
		boot_info->size_of_firmware > MAX_FIRMWARE_SIZE)
	{
		return BL_STATUS_ERROR;
	}

	char log_buf[48];
	uint8_t temp_buf[256] __attribute__((aligned(4)));
	uint32_t source_addr = START_ADDR_OF_UPDATE_REGION + sizeof(fw_header_t);
	uint32_t dest_addr = START_ADDR_OF_PROGRAM_REGION;
	uint32_t bytes_remaining = boot_info->size_of_firmware;
	uint32_t total_size = boot_info->size_of_firmware;
	uint32_t last_erased_sector_addr = 0;

	if (progress_cb)
	{
		prvLogUint(log_buf, "[BL] Copy: ", total_size, 'B');
		progress_cb(0, log_buf);
	}

	while (bytes_remaining > 0)
	{
		uint32_t chunk_size = (bytes_remaining >= 256) ? 256 : bytes_remaining;

		/* Čitaj iz UPDATE regiona u RAM */
		memcpy(temp_buf, (uint8_t *)source_addr, chunk_size);
		if (chunk_size < 256)
		{
			memset(&temp_buf[chunk_size], 0xFF, 256 - chunk_size);
		}

		iap_hal_sector_num_t dest_sector = HAL_IAP_GetSectorNumber(dest_addr);
		iap_hal_sector_addr_t dest_sector_addr =
			HAL_IAP_GetSectorAddress(dest_sector);

		/* Erase ako je novi sektor */
		if (dest_sector_addr != last_erased_sector_addr)
		{
			if (progress_cb)
			{
				prvLogUint(log_buf, "[BL] Erase S:", dest_sector, 0);
				progress_cb(0, log_buf);
			}

			__disable_irq();

			if (HAL_IAP_PrepareSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS)
			{
				__enable_irq();
				if (progress_cb)
					progress_cb(1, "[BL] Prepare sector failed\r\n");
				return BL_STATUS_ERROR;
			}
			if (HAL_IAP_EraseSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS)
			{
				__enable_irq();
				if (progress_cb)
					progress_cb(1, "[BL] Erase sector failed\r\n");
				return BL_STATUS_ERROR;
			}
			__enable_irq();
			last_erased_sector_addr = dest_sector_addr;

			if (progress_cb)
				progress_cb(0, "[BL] Sector erased OK\r\n");
		}

		/* Prepare + Write */
		uint8_t write_retry = 3;
		while (write_retry--)
		{
			__disable_irq();
			if (HAL_IAP_PrepareSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS)
			{
				__enable_irq();
				if (progress_cb)
					progress_cb(1, "[BL] Prepare for write failed\r\n");
				return BL_STATUS_ERROR;
			}
			iap_hal_status_code_t status =
				HAL_IAP_CopyRAM2Flash((uint8_t *)dest_addr, temp_buf, 256);
			__enable_irq();

			if (status != IAP_HAL_CMD_SUCCESS)
			{
				if (progress_cb)
					progress_cb(1, "[BL] Flash write failed\r\n");
				return BL_STATUS_ERROR;
			}

			/* Verifikacija */
			if (memcmp(temp_buf, (void *)dest_addr, chunk_size) == 0)
			{
				break;
			}

			/* Verify failed - erase sector and retry */
			if (progress_cb)
				progress_cb(1, "[BL] Verify failed, retrying\r\n");

			__disable_irq();
			if (HAL_IAP_PrepareSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS)
			{
				__enable_irq();
				if (progress_cb)
					progress_cb(1, "[BL] Re-prepare sector failed\r\n");
				return BL_STATUS_ERROR;
			}
			if (HAL_IAP_EraseSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS)
			{
				__enable_irq();
				if (progress_cb)
					progress_cb(1, "[BL] Re-erase sector failed\r\n");
				return BL_STATUS_ERROR;
			}
			__enable_irq();

			if (write_retry == 0)
			{
				if (progress_cb)
					progress_cb(1, "[BL] Verify failed after retries\r\n");
				return BL_STATUS_ERROR;
			}
		}

		/* Progress: success */
		if (progress_cb)
		{
			uint32_t written = total_size - bytes_remaining + chunk_size;
			uint8_t pct = (uint8_t)((written * 100) / total_size);
			prvLogUint(log_buf, "[BL] ", pct, '%');
			progress_cb(0, log_buf);
		}

		source_addr += 256;
		dest_addr += 256;
		bytes_remaining -= chunk_size;
	}

	return BL_STATUS_SUCCESS;
}

bl_status_t Bootloader_Verify_Message_Crc(bl_t *bl, uint32_t received_crc)
{
	uint32_t crc = 0xFFFFFFFF;
	uint8_t *data_ptr;

	// Odredi odakle čitamo podatke u zavisnosti od strane (0 ili 1)
	if (bl->payload_side == 0)
	{
		data_ptr = &bl->arr[0];
	}
	else
	{
		data_ptr = &bl->arr[128];
	}

	// Računanje CRC-a (standardna implementacija za tablicu od 256 ulaza)
	for (int i = 0; i < bl->len; i++)
	{
		crc = (crc >> 8) ^ crc32_table[(crc ^ data_ptr[i]) & 0xFF];
	}
	crc ^= 0xFFFFFFFF; // Finalni XOR

	if (crc == received_crc)
	{
		return BL_STATUS_SUCCESS;
	}
	else
	{
		return BL_STATUS_INVALID_CRC;
	}
}

bl_status_t Bootloader_Verify_File_Crc(bl_t *bl, uint32_t received_crc)
{
	uint32_t crc = 0xFFFFFFFF;
	uint8_t *data_ptr = (uint8_t *)START_ADDR_OF_UPDATE_REGION;

	// Calculate CRC from beginning of UPDATE_REGION for entire firmware size
	for (uint32_t i = 0; i < bl->size_of_new_firmware; i++)
	{
		crc = (crc >> 8) ^ crc32_table[(crc ^ data_ptr[i]) & 0xFF];
	}
	crc ^= 0xFFFFFFFF; // Final XOR

	if (crc == received_crc)
	{
		return BL_STATUS_SUCCESS;
	}
	else
	{
		return BL_STATUS_INVALID_CRC;
	}
}

int Bootloader_Check_Boot_Request(void)
{
	volatile bl_boot_info_t *info =
		(volatile bl_boot_info_t *)START_ADDR_OF_SETTINGS_REGION;

	return (info->boot_request_flag == BOOT_MAGIC);
}

bl_status_t Bootloader_Clear_Boot_Flag(void)
{
	iap_hal_sector_num_t settings_sector =
		HAL_IAP_GetSectorNumber(START_ADDR_OF_SETTINGS_REGION);

	__disable_irq();

	if (HAL_IAP_PrepareSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS)
	{
		__enable_irq();
		return BL_STATUS_ERROR;
	}

	if (HAL_IAP_EraseSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS)
	{
		__enable_irq();
		return BL_STATUS_ERROR;
	}

	__enable_irq();

	return BL_STATUS_SUCCESS;
}

/********************************* End Of File ********************************/