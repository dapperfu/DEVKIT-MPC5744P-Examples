/*
 * xcp_cfg.h - configuration of the XCP server (xcp/) for XCP on classic CAN.
 * xcp_config.h includes this file through XCP_CFG_HEADER (set in the Makefile).
 */
#ifndef XCP_CFG_H
#define XCP_CFG_H

#define XCP_STATION_ID        "Buttons_Pot_CAN_MPC5744P"

/* Classic CAN: one packet per frame */
#define XCP_MAX_CTO           8
#define XCP_MAX_DTO           8

/* DAQ pool and the one event channel ("10ms") */
#define XCP_MAX_DAQ           2
#define XCP_MAX_ODT           16
#define XCP_MAX_ODT_ENTRY     64
#define XCP_MAX_EVENT         1

/* Commands and the DAQ event both run in the main loop: no lock. xcp_port.c
 * provides the DAQ timestamp (1 us units, 10 ms resolution). */
#define XCP_ENABLE_LOCK       0
#define XCP_ENABLE_TIMESTAMP  1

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
