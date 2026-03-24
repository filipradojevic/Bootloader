/**
 * @file    bl.h
 * @brief   Bl driver.
 * @version	1.0.0
 * @date    20.03.2026
 * @author  Filip Radojevic
 */

#ifndef BL_H
#define BL_H

#ifdef __cplusplus
extern "C"
{
#endif

	/*******************************************************************************
	 * Includes
	 ******************************************************************************/

#include "bl_def.h"
#include "iap.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"

#pragma GCC diagnostic pop
#include <stdint.h>

/*******************************************************************************
 * Defines
 ******************************************************************************/
#define START_ADDR_OF_UPDATE_REGION IAP_HAL_SECTOR_23_ADDR
#define START_ADDR_OF_PROGRAM_REGION IAP_HAL_SECTOR_16_ADDR
#define START_ADDR_OF_SETTINGS_REGION IAP_HAL_SECTOR_7_ADDR
#define END_ADDR_OF_SETTINGS_REGION IAP_HAL_SECTOR_8_ADDR
#define CRC_TABLE_SIZE 256
#define CRC_POSITION_IN_PACKET 140
#define BOOT_MAGIC 0x505442				 // 'B' 'T' 'P' - Bootloader magic number
#define MAX_FIRMWARE_SIZE (224U * 1024U) /* LENGTH of PROGRAM = 224K */
#define IAP_RAMFUNC __attribute__((section(".iap_ram"), noinline))

	typedef void (*bl_progress_cb_t)(uint8_t is_error, const char *msg);

	/*******************************************************************************
	 * Typedefs
	 ******************************************************************************/

	typedef enum bl_status_t
	{
		BL_STATUS_NONE = 0,
		BL_STATUS_SUCCESS = 1,
		BL_STATUS_ERROR = 2,
		BL_STATUS_TIMEOUT = 3,
		BL_STATUS_INVALID_CRC = 4
	} bl_status_t;

	typedef enum bl_flags_t
	{
		BL_FLAGS_NONE = 0,
		BL_FLAG_SUCCESS = 1 << 0,
		BL_FLAG_VALID_FILE_IN_UPDATE_REGION = 1 << 1,
		BL_FLAG_INVALID_FILE_IN_UPDATE_REGION = 1 << 2,
		BL_FLAG_VALID_FILE_IN_APPLICATION_REGION = 1 << 3,
		BL_FLAG_INVALID_FILE_IN_APPLICATION_REGION = 1 << 4,
		BL_FLAG_REBOOT = 1 << 5,
		BL_FLAG_BOOTLOADER_FAILED = 1 << 6,
	} bl_flags_t;

	typedef struct __attribute__((packed))
	{
		uint32_t boot_request_flag;
		uint32_t size_of_firmware;
		uint32_t boot_flags;
		uint32_t crc[2];
	} bl_boot_info_t;

	typedef enum bl_parser_state_e
	{
		BL_PARSER_STATE_INIT = 0,
		BL_PARSER_STATE_DATA = 1,
		BL_PARSER_STATE_FLASH_WRITE = 2,
		BL_PARSER_STATE_CHECK_CRC_OF_FILE = 3,
		BL_PARSER_STATE_COPY_INTO_APPLICATION_REGION = 4
	} bl_parser_state_e;

	typedef struct __attribute__((packed))
	{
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

	typedef struct __attribute__((packed))
	{
		char project_name[16]; /**< Project name, e.g. "Bootloader-main". */
		uint32_t magic;		   /**< Magic value (@ref BL_MAGIC). */
		uint16_t device_id;	   /**< Target device identifier. */
		uint8_t version_major; /**< Firmware major version. */
		uint8_t version_minor; /**< Firmware minor version. */
		uint8_t version_patch; /**< Firmware patch version. */
		uint8_t reserved[7];   /**< Reserved for future use. */
		uint32_t
			firmware_size;	   /**< Size of the firmware payload (without header). */
		uint32_t firmware_crc; /**< CRC-32 of the firmware payload only. */
		char git_hash[8];	   /**< Short git commit hash (8 chars). */
		char git_tag[16];	   /**< Git tag string, e.g. "v1.2.3". */
	} fw_header_t;

	/*******************************************************************************
	 * Variables
	 ******************************************************************************/

	/*******************************************************************************
	 * API
	 ******************************************************************************/

	bl_status_t Bootloader_Verify_Message_Crc(bl_t *bl, uint32_t received_crc);

	bl_status_t Bootloader_Verify_File_Crc(bl_t *bl, uint32_t received_crc);

	bl_status_t Bootloader_Read_Boot_Info(bl_boot_info_t *boot_info);

	bl_status_t Bootloader_Clear_Boot_Info(void);

	bl_status_t Bootloader_Copy_Update_To_Program(bl_boot_info_t *boot_info,
												  bl_progress_cb_t progress_cb);

	bl_status_t Bootloader_Clear_Boot_Flag(void);

	void Bootloader_Jump_To_Application(void);

	int Bootloader_Check_Boot_Request(void);

#ifdef __cplusplus
}
#endif

#endif /* BL_H */
