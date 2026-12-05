XCP server (slave) from the xcp-tooling project, server/src, commit 08c6502
("Stub the same standard commands on the master"). The files are unchanged
copies:

  xcp.h          API and the XCP_MEAS / XCP_CAL annotations
  xcp_config.h   configuration defaults (this example: include/xcp_cfg.h)
  xcp_core.c     protocol, DAQ and the CAN glue (xcp_can_init, xcp_can_rx)
  xcp_symbols.c  binds the XCP_MEAS records to event channels

The FreeRTOS and CAN side for this board is src/xcp_port.c.
