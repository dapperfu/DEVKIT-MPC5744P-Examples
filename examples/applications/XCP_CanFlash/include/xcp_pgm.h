/*
 * xcp_pgm.h - the XCP programming (PGM) commands, shared by the application
 * and the bootloader, and how the application asks for the bootloader.
 */
#ifndef XCP_PGM_H_
#define XCP_PGM_H_

#include <stdint.h>

/* Command codes (ASAM MCD-1 XCP) */
#define CC_PROGRAM_START           0xD2U
#define CC_PROGRAM_CLEAR           0xD1U
#define CC_PROGRAM                 0xD0U
#define CC_PROGRAM_RESET           0xCFU
#define CC_GET_PGM_PROCESSOR_INFO  0xCEU
#define CC_GET_SECTOR_INFO         0xCDU
#define CC_PROGRAM_PREPARE         0xCCU
#define CC_PROGRAM_FORMAT          0xCBU
#define CC_PROGRAM_NEXT            0xCAU
#define CC_PROGRAM_MAX             0xC9U
#define CC_PROGRAM_VERIFY          0xC8U

/* Packet identifiers of the answers */
#define XCP_PID_RES                0xFFU
#define XCP_PID_ERR                0xFEU
#define XCP_PID_EV                 0xFDU
#define XCP_EV_CMD_PENDING         0x05U   /* restarts the master's timeout */

#define XCP_ERR_SEQUENCE           0x29U
#define XCP_ERR_SYNTAX             0x21U
#define XCP_ERR_OUT_OF_RANGE       0x22U
#define XCP_ERR_MODE_NOT_VALID     0x27U

#define XCP_RESOURCE_PGM           0x10U   /* CONNECT: flash programming */

/* GET_PGM_PROCESSOR_INFO: absolute access mode, any order of addresses */
#define XCP_PGM_PROPERTIES         0x41U

/*
 * The request for the bootloader is the functional reset escalation threshold
 * MC_RGM_FRET. It keeps its value through a functional reset, and a power-on
 * or destructive reset sets it to 15, so no RAM has to survive the reset.
 */
#define BOOT_REQUEST_FRET          0x0AU
#define FRET_RESET_VALUE           0x0FU

/* Answers to GET_PGM_PROCESSOR_INFO and GET_SECTOR_INFO, which read only the
 * flash map. res has 8 bytes. Return the length of the answer. */
uint8_t xcp_pgm_processor_info(uint8_t *res);
uint8_t xcp_pgm_sector_info(const uint8_t *cmd, uint8_t len, uint8_t *res);

/* Functional reset of the chip. Does not return. */
void chip_reset(void);

#endif /* XCP_PGM_H_ */
