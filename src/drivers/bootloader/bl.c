/**
 * @file    bms.c
 * @brief   Daly BMS driver.
 * @version	1.0.0
 * @date    18.05.2025
 * @author  LisumLab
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

/*******************************************************************************
 * Code
 ******************************************************************************/

void bl_init(bl_t* bl)
{
	bl->status = BL_STATUS_NONE;
	bl->flags = BL_FLAGS_NONE;
	bl->state = BL_PARSER_STATE_INIT;
	bl->status_sector = IAP_HAL_CMD_SUCCESS;
	bl->current_write_addr = START_ADDR_OF_UPDATE_REGION;
	bl->sector_num = HAL_IAP_GetSectorNumber(bl->current_write_addr);
	bl->sector_addr = HAL_IAP_GetSectorAddress(bl->sector_num);
	bl->offset = 0;
	bl->idx = 0;
	bl->len = 0;
	bl->payload_side = 0;
	memset(bl->arr, 0, sizeof(bl->arr));
	memset(bl->crc, 0, sizeof(bl->crc));
}

bl_status_t bl_sector_update(bl_t* bl)
{
	bl->sector_num = HAL_IAP_GetSectorNumber(bl->current_write_addr);
	bl->sector_addr = HAL_IAP_GetSectorAddress(bl->sector_num);

	/* Save sector that has been erased */
	bl->last_erased_sector_addr = bl->sector_addr;

	__disable_irq();

	if (HAL_IAP_PrepareSector(bl->sector_num, bl->sector_num) !=
		IAP_HAL_CMD_SUCCESS) {
		bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
		return BL_STATUS_ERROR;
	}

	if (HAL_IAP_EraseSector(bl->sector_num, bl->sector_num) !=
		IAP_HAL_CMD_SUCCESS) {
		bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
		return BL_STATUS_ERROR;
	}

	__enable_irq();

	return BL_STATUS_SUCCESS;
}

bl_status_t bl_save_boot_info(bl_t* bl)
{
	bl_boot_info_t boot_info;
	uint8_t temp_buf[256] __attribute__((aligned(4)));

	boot_info.magic = BL_BOOT_MAGIC;
	boot_info.size_of_firmware = bl->size_of_new_firmware;
	boot_info.boot_flags = bl->flags;
	boot_info.crc[0] = bl->crc[0];
	boot_info.crc[1] = bl->crc[1];
	boot_info.boot_request_flag = BOOT_MAGIC;

	iap_hal_sector_num_t settings_sector =
		HAL_IAP_GetSectorNumber(START_ADDR_OF_SETTINGS_REGION);

	/* Erase */
	__disable_irq();
	if (HAL_IAP_PrepareSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS) {
		__enable_irq();
		return BL_STATUS_ERROR;
	}
	if (HAL_IAP_EraseSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS) {
		__enable_irq();
		return BL_STATUS_ERROR;
	}

	/* Write */
	memset(temp_buf, 0xFF, 256);
	memcpy(temp_buf, &boot_info, sizeof(bl_boot_info_t));

	HAL_IAP_PrepareSector(settings_sector, settings_sector);
	iap_hal_status_code_t status = HAL_IAP_CopyRAM2Flash(
		(uint8_t*)START_ADDR_OF_SETTINGS_REGION, temp_buf, 256);
	__enable_irq();

	if (status != IAP_HAL_CMD_SUCCESS)
		return BL_STATUS_ERROR;

	return BL_STATUS_SUCCESS;
}

bl_status_t bl_read_boot_info(bl_boot_info_t* boot_info)
{
	if (boot_info == NULL) {
		return BL_STATUS_ERROR;
	}

	/* Read boot info from Flash SETTINGS region */
	memcpy(boot_info, (void*)START_ADDR_OF_SETTINGS_REGION,
		   sizeof(bl_boot_info_t));

	/* Check magic number */
	if (boot_info->magic != BL_BOOT_MAGIC) {
		return BL_STATUS_ERROR;
	}

	return BL_STATUS_SUCCESS;
}

bl_status_t bl_clear_boot_info(void)
{
	/* Erase SETTINGS sector */
	iap_hal_sector_num_t settings_sector =
		HAL_IAP_GetSectorNumber(START_ADDR_OF_SETTINGS_REGION);

	if (HAL_IAP_PrepareSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS) {
		return BL_STATUS_ERROR;
	}

	if (HAL_IAP_EraseSector(settings_sector, settings_sector) !=
		IAP_HAL_CMD_SUCCESS) {
		return BL_STATUS_ERROR;
	}

	return BL_STATUS_SUCCESS;
}

bl_status_t bl_copy_update_to_program(bl_boot_info_t* boot_info)
{
	uint8_t temp_buf[256] __attribute__((aligned(4)));
	uint32_t source_addr = START_ADDR_OF_UPDATE_REGION;
	uint32_t dest_addr = START_ADDR_OF_PROGRAM_REGION;
	uint32_t bytes_remaining = boot_info->size_of_firmware;
	uint32_t last_erased_sector_addr = 0;
	iap_hal_status_code_t status;

	/* Copy firmware from Flash UPDATE region to Flash PROGRAM region */
	/* Uses RAM buffer as intermediate storage for 256-byte chunks */
	while (bytes_remaining > 0) {
		uint32_t chunk_size = (bytes_remaining >= 256) ? 256 : bytes_remaining;

		/* Step 1: Read from Flash (UPDATE region) to RAM buffer */
		memcpy(temp_buf, (uint8_t*)source_addr, chunk_size);

		/* If less than 256 bytes, pad with 0xFF */
		if (chunk_size < 256) {
			memset(&temp_buf[chunk_size], 0xFF, 256 - chunk_size);
		}

		/* Get destination sector info */
		iap_hal_sector_num_t dest_sector = HAL_IAP_GetSectorNumber(dest_addr);
		iap_hal_sector_addr_t dest_sector_addr =
			HAL_IAP_GetSectorAddress(dest_sector);

		/* Erase sector if this is a new sector */
		if (dest_sector_addr != last_erased_sector_addr) {
			if (HAL_IAP_PrepareSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS) {
				return BL_STATUS_ERROR;
			}

			if (HAL_IAP_EraseSector(dest_sector, dest_sector) !=
				IAP_HAL_CMD_SUCCESS) {
				return BL_STATUS_ERROR;
			}

			last_erased_sector_addr = dest_sector_addr;
		}

		/* Prepare sector for writing */
		__disable_irq();
		HAL_IAP_PrepareSector(dest_sector, dest_sector);

		/* Step 2: Write from RAM buffer to Flash (PROGRAM region) */
		status = HAL_IAP_CopyRAM2Flash((uint8_t*)dest_addr, temp_buf, 256);
		__enable_irq();

		if (status != IAP_HAL_CMD_SUCCESS) {
			return BL_STATUS_ERROR;
		}

		/* Verify the write */
		if (memcmp(temp_buf, (void*)dest_addr, chunk_size) != 0) {
			return BL_STATUS_ERROR;
		}

		/* Move to next chunk */
		source_addr += 256;
		dest_addr += 256;
		bytes_remaining -= chunk_size;
	}

	return BL_STATUS_SUCCESS;
}

bl_status_t bl_verify_crc(bl_t* bl, uint32_t received_crc)
{
	uint32_t crc = 0xFFFFFFFF;
	uint8_t* data_ptr;

	// Odredi odakle čitamo podatke u zavisnosti od strane (0 ili 1)
	if (bl->payload_side == 0) {
		data_ptr = &bl->arr[0];
	} else {
		data_ptr = &bl->arr[128];
	}

	// Računanje CRC-a (standardna implementacija za tablicu od 256 ulaza)
	for (int i = 0; i < bl->len; i++) {
		crc = (crc >> 8) ^ crc32_table[(crc ^ data_ptr[i]) & 0xFF];
	}
	crc ^= 0xFFFFFFFF; // Finalni XOR

	if (crc == received_crc) {
		return BL_STATUS_SUCCESS;
	} else {
		return BL_STATUS_INVALID_CRC;
	}
}

bl_status_t bl_verify_file_crc(bl_t* bl, uint32_t received_crc)
{
	uint32_t crc = 0xFFFFFFFF;
	uint8_t* data_ptr = (uint8_t*)START_ADDR_OF_UPDATE_REGION;

	// Calculate CRC from beginning of UPDATE_REGION for entire firmware size
	for (uint32_t i = 0; i < bl->size_of_new_firmware; i++) {
		crc = (crc >> 8) ^ crc32_table[(crc ^ data_ptr[i]) & 0xFF];
	}
	crc ^= 0xFFFFFFFF; // Final XOR

	if (crc == received_crc) {
		return BL_STATUS_SUCCESS;
	} else {
		return BL_STATUS_INVALID_CRC;
	}
}

bl_status_t bl_process_update(bl_t* bl,
							  mavlink_file_transfer_protocol_t* ftp_data)
{
	switch (bl->state) {

	case BL_PARSER_STATE_INIT:

		bl_init(bl);

		if (bl->offset == 0) {
			bl_sector_update(bl);
		}

		bl->payload_side = 0;
		bl->state = BL_PARSER_STATE_DATA;

		return BL_STATUS_SUCCESS;

	case BL_PARSER_STATE_DATA: {

		uint8_t len = ftp_data->payload[4];
		uint16_t buffer_offset = (bl->payload_side == 0) ? 0 : 128;

		/* Save to know exact size of the new firmware */
		bl->size_of_new_firmware =
			ftp_data->payload[8] << 24 | ftp_data->payload[9] << 16 |
			ftp_data->payload[10] << 8 | ftp_data->payload[11];

		if (bl->len > 128) {
			bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
			return BL_STATUS_ERROR;
		}

		memcpy(&bl->arr[buffer_offset], &ftp_data->payload[12], len);
		bl->len = len;

		uint32_t received_crc;
		memcpy(&received_crc, &ftp_data->payload[140], 4);

		if (len == 0) {
			/* Switch state and check CRC of the entire file */
			bl->state = BL_PARSER_STATE_CHECK_CRC_OF_FILE;
			return bl_process_update(bl, ftp_data);
		}

		if (bl_verify_crc(bl, received_crc) != BL_STATUS_SUCCESS) {
			return BL_STATUS_INVALID_CRC;
		}

		if (len > 0 && len < 128) {
			bl->payload_side = 1;
			bl->state = BL_PARSER_STATE_FLASH_WRITE;
			return bl_process_update(bl, ftp_data);
		}

		if (bl->payload_side == 0) {
			bl->payload_side = 1;
			return BL_STATUS_SUCCESS;
		} else {
			bl->state = BL_PARSER_STATE_FLASH_WRITE;
			return bl_process_update(bl, ftp_data);
		}
	}

	case BL_PARSER_STATE_FLASH_WRITE: {
		iap_hal_status_code_t status;

		bl->sector_num = HAL_IAP_GetSectorNumber(bl->current_write_addr);
		bl->sector_addr = HAL_IAP_GetSectorAddress(bl->sector_num);

		/* 1. Provera da li treba brisati novi sektor */
		if (bl->sector_addr != bl->last_erased_sector_addr) {
			if (bl_sector_update(bl) != BL_STATUS_SUCCESS) {
				return BL_STATUS_ERROR;
			}
		}

		__disable_irq();
		/* 2. KLJUČNI KORAK: Ponovna priprema sektora neposredno pre upisa! */
		/* Bez ovoga IAP uvek vraća grešku ili izaziva Hard Fault */
		HAL_IAP_PrepareSector(bl->sector_num, bl->sector_num);

		/* 3. Upis u Flash */
		status = HAL_IAP_CopyRAM2Flash((uint8_t*)bl->current_write_addr,
									   bl->arr, 256);

		__enable_irq();

		if (status != IAP_HAL_CMD_SUCCESS) {
			bl->status = BL_STATUS_ERROR;
			bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
			// Ovde možeš dodati bl->status_sector = status; radi lakšeg debuga
			return BL_STATUS_ERROR;
		}

		/* 4. Verifikacija (memcmp) */
		if (memcmp(bl->arr, (void*)bl->current_write_addr, 256) != 0) {
			bl->status = BL_STATUS_ERROR;
			bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
			return BL_STATUS_ERROR;
		}

		memset(bl->arr, 0, sizeof(bl->arr));

		bl->current_write_addr += 256;
		bl->offset += 256;
		bl->payload_side = 0;
		bl->state = BL_PARSER_STATE_DATA;

		return BL_STATUS_SUCCESS;
	}

	case BL_PARSER_STATE_CHECK_CRC_OF_FILE: {
		uint32_t received_crc;
		memcpy(&received_crc, &ftp_data->payload[CRC_POSITION_IN_PACKET], 4);

		if (bl_verify_file_crc(bl, received_crc) != BL_STATUS_SUCCESS) {
			bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
			return BL_STATUS_INVALID_CRC;
		}

		bl->flags |= BL_FLAG_VALID_FILE_IN_UPDATE_REGION | BL_FLAG_REBOOT;
		bl->state = BL_PARSER_STATE_COPY_INTO_APPLICATION_REGION;

		/* Save flags */
		bl_save_boot_info(bl);

		return BL_STATUS_SUCCESS;
	}

	case BL_PARSER_STATE_COPY_INTO_APPLICATION_REGION: {
		if (bl_save_boot_info(bl) != BL_STATUS_SUCCESS) {
			bl->flags |= BL_FLAG_BOOTLOADER_FAILED;
			return BL_STATUS_ERROR;
		}

		bl->flags |= BL_FLAG_REBOOT;
		return BL_STATUS_SUCCESS;
	}

	default:
		bl->state = BL_PARSER_STATE_INIT;
		break;
	}

	return BL_STATUS_SUCCESS;
}

void jump_to_application(void)
{
	uint32_t app_stack = *(volatile uint32_t*)START_ADDR_OF_PROGRAM_REGION;
	uint32_t app_reset =
		*(volatile uint32_t*)(START_ADDR_OF_PROGRAM_REGION + 4);

	void (*app_entry)(void) = (void*)app_reset;

	/* Disable interrupts prvo, pre svega */
	__disable_irq();

	/* Disable SysTick koji bootloader možda koristi */
	SysTick->CTRL = 0;
	SysTick->LOAD = 0;
	SysTick->VAL = 0;

	/* Set vector table */
	SCB->VTOR = START_ADDR_OF_PROGRAM_REGION;

	/* Barijere da se osigura da je VTOR upisan pre skoka */
	__DSB();
	__ISB();

	/* Set stack pointer */
	__set_MSP(app_stack);

	/* Jump */
	app_entry();
}

__attribute__((section(".loader"))) __attribute__((noinline)) int
is_boot_requested(void)
{
	volatile bl_boot_info_t* info =
		(volatile bl_boot_info_t*)START_ADDR_OF_SETTINGS_REGION;

	return (info->boot_request_flag == BOOT_MAGIC);
}

__attribute__((section(".loader"))) __attribute__((noinline)) void
clear_boot_flag(void)
{
	/* Samo erase sektora - flag se briše, ostalo se gubi */
	/* bl_read_boot_info treba da se pozove PRE clear-a   */
	iap_hal_sector_num_t sector =
		HAL_IAP_GetSectorNumber(START_ADDR_OF_SETTINGS_REGION);

	__disable_irq();
	HAL_IAP_PrepareSector(sector, sector);
	HAL_IAP_EraseSector(sector, sector);
	__enable_irq();
}

/********************************* End Of File ********************************/