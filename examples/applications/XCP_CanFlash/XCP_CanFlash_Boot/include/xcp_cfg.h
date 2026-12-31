/*
 * xcp_cfg.h - configuration for xcp.h, of which the bootloader uses only the
 * XCP_MEAS records (for the A2L file). Its protocol is in src/boot_xcp.c.
 */
#ifndef XCP_CFG_H
#define XCP_CFG_H

#define XCP_STATION_ID        "XCP_CanFlash_Boot"

/* Classic CAN: one packet per frame */
#define XCP_MAX_CTO           8
#define XCP_MAX_DTO           8

#define XCP_ENABLE_LOCK       0
#define XCP_ENABLE_TIMESTAMP  0

#endif /* XCP_CFG_H */
