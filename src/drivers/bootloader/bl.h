/**
 * @file    bl.h
 * @brief   Daly Bl driver.
 * @version	1.0.0
 * @date    05.03.2026
 * @author  LisumLab
 */

#ifndef BL_H
#define BL_H

#ifdef __cplusplus
extern "C" {
#endif

/*******************************************************************************
 * Includes
 ******************************************************************************/

#include "bl_def.h"
#include "iap.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"

#include "mav.h"
#pragma GCC diagnostic pop
#include <stdint.h>

/*******************************************************************************
 * Defines
 ******************************************************************************/
#define START_ADDR_OF_UPDATE_REGION IAP_HAL_SECTOR_23_ADDR
#define START_ADDR_OF_PROGRAM_REGION IAP_HAL_SECTOR_16_ADDR
#define START_ADDR_OF_SETTINGS_REGION IAP_HAL_SECTOR_7_ADDR
#define CRC_TABLE_SIZE 256
#define CRC_POSITION_IN_PACKET 140
#define BL_BOOT_MAGIC 0xB00710AD // stavi iz gasa BTP
#define BOOT_MAGIC 0x425450		 // 'B' 'T' 'P' - Bootloader magic number

/*******************************************************************************
 * Typedefs
 ******************************************************************************/

typedef enum bl_status_t {
	BL_STATUS_NONE = 0,
	BL_STATUS_SUCCESS = 1,
	BL_STATUS_ERROR = 2,
	BL_STATUS_TIMEOUT = 3,
	BL_STATUS_INVALID_CRC = 4
} bl_status_t;

typedef enum bl_flags_t {
	BL_FLAGS_NONE = 0,
	BL_FLAG_SUCCESS = 1 << 0,
	BL_FLAG_VALID_FILE_IN_UPDATE_REGION = 1 << 1,
	BL_FLAG_INVALID_FILE_IN_UPDATE_REGION = 1 << 2,
	BL_FLAG_VALID_FILE_IN_APPLICATION_REGION = 1 << 3,
	BL_FLAG_INVALID_FILE_IN_APPLICATION_REGION = 1 << 4,
	BL_FLAG_REBOOT = 1 << 5,
	BL_FLAG_BOOTLOADER_FAILED = 1 << 6,
} bl_flags_t;

typedef struct {
	uint32_t magic;
	uint32_t size_of_firmware;
	uint32_t boot_flags;
	uint32_t crc[2];
	uint32_t boot_request_flag;
} bl_boot_info_t;

typedef enum bl_parser_state_e {
	BL_PARSER_STATE_INIT = 0,
	BL_PARSER_STATE_DATA = 1,
	BL_PARSER_STATE_FLASH_WRITE = 2,
	BL_PARSER_STATE_CHECK_CRC_OF_FILE = 3,
	BL_PARSER_STATE_COPY_INTO_APPLICATION_REGION = 4
} bl_parser_state_e;

typedef struct __attribute__((packed)) {
	uint8_t arr[256] __attribute__((aligned(4)));
	bl_status_t status;
	bl_flags_t flags;
	bl_parser_state_e state;
	iap_hal_sector_num_t sector_num;
	iap_hal_sector_addr_t sector_addr;
	iap_hal_sector_addr_t last_erased_sector_addr;
	uint32_t current_write_addr;
	uint32_t offset;
	uint32_t size_of_new_firmware;
	uint16_t idx;
	uint8_t len;
	uint8_t payload_side;
	uint8_t status_sector;
	uint8_t crc[2];
} bl_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/

/*******************************************************************************
 * API
 ******************************************************************************/

void bl_init(bl_t* bl);

bl_status_t bl_sector_update(bl_t* bl);

bl_status_t bl_verify_crc(bl_t* bl, uint32_t received_crc);

bl_status_t bl_verify_file_crc(bl_t* bl, uint32_t received_crc);

bl_status_t bl_process_update(bl_t* bl,
							  mavlink_file_transfer_protocol_t* ftp_data);

bl_status_t bl_save_boot_info(bl_t* bl);

bl_status_t bl_read_boot_info(bl_boot_info_t* boot_info);

bl_status_t bl_clear_boot_info(void);

bl_status_t bl_copy_update_to_program(bl_boot_info_t* boot_info);

void jump_to_application(void);

void clear_boot_flag(void);

int is_boot_requested(void);

#ifdef __cplusplus
}
#endif

#endif /* BL_H */
