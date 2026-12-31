/*
 * boot_xcp.c - the bootloader's XCP slave. It knows the commands to connect,
 * to read and to program flash (ASAM MCD-1 XCP, absolute access mode, master
 * block mode), and none to measure or calibrate.
 */
#include <string.h>
#include "MPC5744P.h"
#include "project.h"
#include "board.h"
#include "boot_xcp.h"
#include "can.h"
#include "flash.h"
#include "image.h"
#include "led.h"
#include "xcp.h"
#include "xcp_pgm.h"

#define CC_CONNECT             0xFFU
#define CC_DISCONNECT          0xFEU
#define CC_GET_STATUS          0xFDU
#define CC_SYNCH               0xFCU
#define CC_GET_COMM_MODE_INFO  0xFBU
#define CC_GET_ID              0xFAU
#define CC_SET_MTA             0xF6U
#define CC_UPLOAD              0xF5U
#define CC_SHORT_UPLOAD        0xF4U
#define CC_BUILD_CHECKSUM      0xF3U

#define ERR_CMD_SYNCH          0x00U
#define ERR_CMD_UNKNOWN        0x20U
#define ERR_ACCESS_DENIED      0x24U
#define ERR_GENERIC            0x31U
#define ERR_VERIFY             0x32U

#define CTO                    8U      /* MAX_CTO on classic CAN */
#define DATA_PER_FRAME         6U      /* of PROGRAM and PROGRAM_NEXT */
#define BLOCK_FRAMES           43U     /* 255 bytes in frames of 6 */
#define CHECKSUM_CRC_32        0x09U   /* the CRC-32 of Ethernet and zip */

#define TX_WAIT_TICKS          2U      /* for the answer before this one */
#define PENDING_TICKS          2U      /* EV_CMD_PENDING every 20 ms */
#define IDLE_TICKS             3000U   /* 30 s */

#define SRAM_BASE              0x40000000UL
#define SRAM_SIZE              0x00060000UL

/* For the A2L file: what the bootloader did since it started */
volatile uint32_t XCP_MEAS(boot_bytes_programmed, "");
volatile uint32_t XCP_MEAS(boot_last_error, "");   /* XCP error code */

/* Commands that arrive while the flash is busy. Holds a whole block. */
#define QUEUE_SIZE  64U                /* power of 2 */
static can_frame_t queue[QUEUE_SIZE];
static uint32_t queue_in;
static uint32_t queue_out;

static uint8_t connected;
static uint8_t programming;            /* after PROGRAM_START */
static uint8_t resetting;              /* after PROGRAM_RESET */
static uint32_t mta;                   /* memory transfer address */
static uint8_t block_left;             /* bytes that PROGRAM_NEXT still has */
static uint8_t block_error;
static uint32_t busy_since;

static const char station_id[] = XCP_STATION_ID;

static uint32_t get32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void send(const uint8_t *data, uint8_t len)
{
    (void)can_send(CAN_MB_XCP_TX, CAN_ID_XCP_RES, data, len, TX_WAIT_TICKS);
}

static void receive(void)
{
    can_frame_t frame;

    if (can_receive(&frame) == 0) {
        if ((queue_in - queue_out) < QUEUE_SIZE) {
            queue[queue_in % QUEUE_SIZE] = frame;
            queue_in++;
        }
    }
}

/* The flash works, or a checksum takes long: keep receiving, and tell the
 * master to go on waiting. */
void flash_busy(void)
{
    static const uint8_t pending[2] = { XCP_PID_EV, XCP_EV_CMD_PENDING };

    receive();
    if ((led_ticks() - busy_since) >= PENDING_TICKS) {
        busy_since = led_ticks();
        SIUL2.GPDO[PIN_LED_BLUE].R ^= 1U;
        send(pending, sizeof pending);
    }
}

static uint8_t error_of(image_status_t status)
{
    switch (status) {
    case IMAGE_OK:       return 0;
    case IMAGE_RANGE:    return ERR_ACCESS_DENIED;
    case IMAGE_ALIGN:    return XCP_ERR_OUT_OF_RANGE;
    case IMAGE_SEQUENCE: return XCP_ERR_SEQUENCE;
    case IMAGE_HEADER:   return ERR_VERIFY;
    default:             return ERR_GENERIC;
    }
}

/* Read the application's flash as it will be, the bootloader or the RAM */
static int read_memory(uint32_t addr, uint8_t *data, uint32_t len)
{
    if (((addr >= BOOT_FLASH_BASE) &&
         ((addr - BOOT_FLASH_BASE) <= (BOOT_FLASH_SIZE - len))) ||
        ((addr >= SRAM_BASE) && ((addr - SRAM_BASE) <= (SRAM_SIZE - len)))) {
        memcpy(data, (const void *)addr, len);
        return 0;
    }
    return image_read(addr, data, len);
}

static int checksum(uint32_t addr, uint32_t len, uint32_t *result)
{
    static const uint32_t table[16] = {
        0x00000000UL, 0x1DB71064UL, 0x3B6E20C8UL, 0x26D930ACUL,
        0x76DC4190UL, 0x6B6B51F4UL, 0x4DB26158UL, 0x5005713CUL,
        0xEDB88320UL, 0xF00F9344UL, 0xD6D6A3E8UL, 0xCB61B38CUL,
        0x9B64C2B0UL, 0x86D3D2D4UL, 0xA00AE278UL, 0xBDBDF21CUL
    };
    uint32_t crc = 0xFFFFFFFFUL;
    uint8_t byte;

    for (; len != 0U; len--) {
        if (image_read(addr, &byte, 1) != 0) {
            return -1;
        }
        crc ^= byte;
        crc = table[crc & 0xFU] ^ (crc >> 4);
        crc = table[crc & 0xFU] ^ (crc >> 4);
        addr++;
        if ((addr & 0x3FU) == 0U) {
            flash_busy();
        }
    }
    *result = ~crc;
    return 0;
}

/* Program bytes at the MTA. Returns an error code or 0. */
static uint8_t program(const uint8_t *data, uint8_t len)
{
    uint8_t err = error_of(image_write(mta, data, len));

    if (err == 0U) {
        mta += len;
        boot_bytes_programmed += len;
    }
    return err;
}

static void session_end(void)
{
    if (image_changing()) {
        image_abandon();               /* incomplete: must not be started */
    }
    programming = 0;
    block_left = 0;
}

static void answer_program_start(uint8_t *r, uint8_t *len)
{
    session_end();
    programming = 1;
    r[0] = XCP_PID_RES;
    r[1] = 0;
    r[2] = 0x01;                       /* COMM_MODE_PGM: master block mode */
    r[3] = CTO;                        /* MAX_CTO_PGM */
    r[4] = BLOCK_FRAMES;               /* MAX_BS_PGM */
    r[5] = 0;                          /* MIN_ST_PGM: no pause needed */
    r[6] = 0;                          /* no interleaved mode */
    *len = 7;
}

/* PROGRAM and PROGRAM_NEXT. Returns 1 when an answer is due: at the end of
 * the block, also for an error in the middle of it. */
static int program_block(const uint8_t *c, uint8_t len, uint8_t *err)
{
    uint8_t n;

    if (c[0] == CC_PROGRAM) {
        block_left = c[1];
        block_error = 0;
    } else if ((block_left == 0U) || (c[1] != block_left)) {
        *err = XCP_ERR_SEQUENCE;       /* a frame was lost */
        block_left = 0;
        return 1;
    } else {
        /* the block goes on */
    }

    n = (block_left > DATA_PER_FRAME) ? DATA_PER_FRAME : block_left;
    if (len < (uint8_t)(2U + n)) {
        *err = XCP_ERR_SYNTAX;
        block_left = 0;
        return 1;
    }
    /* No data at all is the end of a segment. The next one can begin in the
     * same doubleword, so the collected bytes wait for more. */
    if ((n != 0U) && (block_error == 0U)) {
        block_error = program(&c[2], n);
    }
    block_left = (uint8_t)(block_left - n);
    *err = block_error;
    return block_left == 0U;
}

static void command(const uint8_t *c, uint8_t len)
{
    uint8_t r[CTO];
    uint8_t rl = 1;
    uint8_t err = 0;
    uint32_t value;

    if (len == 0U) {
        return;
    }
    if (!connected && (c[0] != CC_CONNECT)) {
        return;                        /* silent, as the standard requires */
    }
    busy_since = led_ticks();
    memset(r, 0, sizeof r);
    r[0] = XCP_PID_RES;

    /* What needs parameters, and how many bytes it has with them */
    if ((((c[0] == CC_SET_MTA) || (c[0] == CC_SHORT_UPLOAD) ||
          (c[0] == CC_BUILD_CHECKSUM) || (c[0] == CC_PROGRAM_CLEAR) ||
          (c[0] == CC_PROGRAM_MAX) || (c[0] == CC_PROGRAM_VERIFY)) &&
         (len < 8U)) ||
        (((c[0] == CC_CONNECT) || (c[0] == CC_GET_ID) ||
          (c[0] == CC_UPLOAD) || (c[0] == CC_PROGRAM) ||
          (c[0] == CC_PROGRAM_NEXT)) && (len < 2U))) {
        err = XCP_ERR_SYNTAX;
    } else if (!programming &&
               ((c[0] == CC_PROGRAM_CLEAR) || (c[0] == CC_PROGRAM) ||
                (c[0] == CC_PROGRAM_NEXT) || (c[0] == CC_PROGRAM_MAX) ||
                (c[0] == CC_PROGRAM_VERIFY) || (c[0] == CC_PROGRAM_RESET))) {
        err = XCP_ERR_SEQUENCE;
    } else {
        switch (c[0]) {
        case CC_CONNECT:
            session_end();
            connected = 1;
            mta = 0;
            r[1] = XCP_RESOURCE_PGM;
            r[2] = 0x81;               /* Motorola byte order, bytes, more in
                                        * GET_COMM_MODE_INFO */
            r[3] = CTO;
            r[5] = CTO;                /* MAX_DTO */
            r[6] = 1;                  /* protocol layer version */
            r[7] = 1;                  /* transport layer version */
            rl = 8;
            break;

        case CC_DISCONNECT:
            session_end();
            connected = 0;
            break;

        case CC_GET_STATUS:            /* nothing runs, nothing is locked */
            rl = 6;
            break;

        case CC_SYNCH:
            block_left = 0;
            r[0] = XCP_PID_ERR;
            r[1] = ERR_CMD_SYNCH;
            rl = 2;
            break;

        case CC_GET_COMM_MODE_INFO:
            r[7] = 0x10;               /* driver version 1.0 */
            rl = 8;
            break;

        case CC_GET_ID:
            if (c[1] <= 1U) {          /* text, or A2L name without path */
                mta = (uint32_t)station_id;
                put32(&r[4], sizeof station_id - 1U);
            }
            rl = 8;
            break;

        case CC_SET_MTA:
            mta = get32(&c[4]);
            break;

        case CC_SHORT_UPLOAD:
        case CC_UPLOAD:
            if (c[0] == CC_SHORT_UPLOAD) {
                mta = get32(&c[4]);
            }
            if (c[1] > (CTO - 1U)) {
                err = XCP_ERR_OUT_OF_RANGE;
            } else if (read_memory(mta, &r[1], c[1]) != 0) {
                err = ERR_ACCESS_DENIED;
            } else {
                mta += c[1];
                rl = (uint8_t)(1U + c[1]);
            }
            break;

        case CC_BUILD_CHECKSUM:
            err = error_of(image_flush());
            if ((err == 0U) && (checksum(mta, get32(&c[4]), &value) != 0)) {
                err = ERR_ACCESS_DENIED;
            }
            if (err == 0U) {
                mta += get32(&c[4]);
                r[1] = CHECKSUM_CRC_32;
                put32(&r[4], value);
                rl = 8;
            }
            break;

        case CC_GET_PGM_PROCESSOR_INFO:
            rl = xcp_pgm_processor_info(r);
            break;

        case CC_GET_SECTOR_INFO:
            rl = xcp_pgm_sector_info(c, len, r);
            break;

        case CC_PROGRAM_START:
            answer_program_start(r, &rl);
            break;

        case CC_PROGRAM_CLEAR:
            err = (c[1] != 0U) ? XCP_ERR_MODE_NOT_VALID
                               : error_of(image_clear(mta, get32(&c[4])));
            break;

        case CC_PROGRAM:
        case CC_PROGRAM_NEXT:
            if (!program_block(c, len, &err)) {
                return;
            }
            break;

        case CC_PROGRAM_MAX:
            err = program(&c[1], CTO - 1U);
            break;

        case CC_PROGRAM_VERIFY:        /* mode 0: the slave checks itself */
            err = (c[1] != 0U) ? XCP_ERR_MODE_NOT_VALID
                               : error_of(image_check());
            break;

        case CC_PROGRAM_RESET:
            if (image_changing()) {
                err = error_of(image_commit());
            }
            resetting = (uint8_t)(err == 0U);
            break;

        default:
            err = ERR_CMD_UNKNOWN;
            break;
        }
    }

    if (err != 0U) {
        boot_last_error = err;
        r[0] = XCP_PID_ERR;
        r[1] = err;
        rl = 2;
    }
    send(r, rl);
}

void boot_xcp_run(int handed_over)
{
    uint32_t entry;
    uint32_t heard;
    uint8_t r[CTO];
    uint8_t rl;

    if (handed_over) {
        connected = 1;
        answer_program_start(r, &rl);
        send(r, rl);
    }

    heard = led_ticks();
    for (;;) {
        receive();
        if (queue_out != queue_in) {
            command(queue[queue_out % QUEUE_SIZE].data,
                    queue[queue_out % QUEUE_SIZE].dlc);
            queue_out++;
            heard = led_ticks();
        }

        if (resetting) {
            can_flush(CAN_MB_XCP_TX, TX_WAIT_TICKS); /* the answer first */
            chip_reset();
        }

        /* The application handed over, and then the master left without
         * changing anything: back to the application. */
        if (handed_over && !image_changing() &&
            (!connected || ((led_ticks() - heard) >= IDLE_TICKS)) &&
            image_bootable(&entry)) {
            can_flush(CAN_MB_XCP_TX, TX_WAIT_TICKS);
            chip_reset();
        }
    }
}
