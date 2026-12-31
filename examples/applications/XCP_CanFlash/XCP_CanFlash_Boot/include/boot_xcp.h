/*
 * boot_xcp.h - the bootloader's XCP slave: flash programming (PGM) on
 * FlexCAN_0 with the identifiers of the application.
 */
#ifndef BOOT_XCP_H_
#define BOOT_XCP_H_

/* Serve the XCP master until the chip is reset. handed_over is 1 when the
 * application received PROGRAM_START and left the answer to the bootloader.
 * Call after can_init() and boot_time_init(). */
void boot_xcp_run(int handed_over);

#endif /* BOOT_XCP_H_ */
