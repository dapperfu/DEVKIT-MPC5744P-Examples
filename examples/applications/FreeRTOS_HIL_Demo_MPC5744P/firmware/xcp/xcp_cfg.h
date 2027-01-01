/*
 * xcp_cfg.h - configuration of the XCP server (xcp/) for XCP on classic CAN.
 * xcp_config.h includes this file through XCP_CFG_HEADER (set in the Makefile).
 */
#ifndef XCP_CFG_H
#define XCP_CFG_H

#define XCP_STATION_ID        "FreeRTOS_HIL_Demo_MPC5744P"

/* Classic CAN: one packet per frame */
#define XCP_MAX_CTO           8
#define XCP_MAX_DTO           8

/* DAQ pool and event channels (ten, xcp_port.c) */
#define XCP_MAX_DAQ           10
#define XCP_MAX_ODT           64
#define XCP_MAX_ODT_ENTRY     256
#define XCP_MAX_EVENT         10

/* xcp_port.c provides the lock (a mutex: commands and DAQ events run in
 * different tasks). No DAQ timestamp: it takes 4 of the 8 bytes of a frame,
 * and a float then fits in no packet. Put Wave_Time_ms in the list instead. */
#define XCP_ENABLE_LOCK       1
#define XCP_ENABLE_TIMESTAMP  0

/* Memory the master may read and write. An address outside these ranges
 * gets an error response in place of a machine check exception. */
#ifdef __cplusplus
extern "C" {
#endif
int xcp_mem_ok(const void *ptr, unsigned long len, int write);
#ifdef __cplusplus
}
#endif
#define XCP_READ_ALLOWED(p, n)   xcp_mem_ok((p), (unsigned long)(n), 0)
#define XCP_WRITE_ALLOWED(p, n)  xcp_mem_ok((p), (unsigned long)(n), 1)

#endif /* XCP_CFG_H */
