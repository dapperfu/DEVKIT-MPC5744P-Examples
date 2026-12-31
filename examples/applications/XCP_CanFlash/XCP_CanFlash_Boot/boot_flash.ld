/*
 * boot_flash.ld - flash layout of the bootloader: the two 16 KB blocks at
 * 0x00F98000 (read-while-write partition 1). The boot header is at boot
 * location 0, which the chip looks at before the application's at 0x00FA0000.
 *
 * The symbols are those of platform/MPC5744P/Linker_Files/57xx_flash.ld, for
 * the same startup.S.
 */
ENTRY(_start)

__STACK_SIZE           = 4096 ;

SRAM_SIZE              = 384K ;
SRAM_BASE_ADDR         = 0x40000000 ;
LOCALDMEM_SIZE         = 64K ;
LOCALDMEM_BASE_ADDR    = 0x50800000 ;

MEMORY
{
    flash_rchw     : org = 0x00F98000, len = 0x4
    cpu0_reset_vec : org = 0x00F98004, len = 0x4
    m_text         : org = 0x00F98010, len = 32K - 0x10
    m_data         : org = 0x40000000, len = 384K
    local_dmem     : org = 0x50800000, len = 64K
}

/* Named, so that the linker does not put the ELF headers into a segment of
 * their own at 0x00F90000, where the chip has no memory */
PHDRS
{
    flash PT_LOAD FLAGS(5) ;
    data  PT_LOAD FLAGS(6) ;
    bss   PT_LOAD FLAGS(6) ;
    stack PT_LOAD FLAGS(6) ;
}

SECTIONS
{
    .rchw : { KEEP(*(.rchw)) } > flash_rchw :flash
    .cpu0_reset_vector : { KEEP(*(.cpu0_reset_vector)) } > cpu0_reset_vec

    .startup : ALIGN(16) { *(.startup) } > m_text

    /* IVPR holds the upper 24 bits of the address */
    .core_exceptions_table : ALIGN(256)
    {
      KEEP(*(.core_exceptions_table))
    } > m_text

    .text :
    {
      *(.text.startup)
      *(.text)
      *(.text.*)
      KEEP (*(.init))
      KEEP (*(.fini))
      . = ALIGN(16);
    } > m_text

    .rodata :
    {
      *(.rodata)
      *(.rodata.*)
      *(.got1)
    } > m_text

    /* XCP_MEAS records, for xcp-a2l */
    xcp_symbols : ALIGN(4) { KEEP(*(xcp_symbols)) } > m_text

    .eh_frame_hdr : { *(.eh_frame_hdr) } > m_text
    .eh_frame     : { KEEP (*(.eh_frame)) } > m_text

    .data :
    {
      *(.data)
      *(.data.*)
      *(.got.plt)
      *(.got)
      *(.got2)
      *(.fixup)
      . = ALIGN(4);
    } > m_data AT>m_text :data

    .sdata2 :
    {
      *(.sdata2)
      *(.sdata2.*)
    } > m_data AT>m_text

    .sbss2 (NOLOAD) :
    {
      *(.sbss2)
      *(.sbss2.*)
    } > m_data

    .sdata :
    {
      *(.sdata)
      *(.sdata.*)
    } > m_data AT>m_text

    .bss (NOLOAD) :
    {
      __BSS_START = .;
      *(.sbss)
      *(.sbss.*)
      *(.bss)
      *(.bss.*)
      *(COMMON)
      __BSS_END = .;
    } > m_data :bss

    /* Not cleared by startup.S (which does write all RAM once, for its ECC) */
    .noinit (NOLOAD) : { *(.noinit) } > m_data

    .stack (NOLOAD) : ALIGN(16)
    {
      _stack_end = . ;
      . += __STACK_SIZE ;
      _stack_addr = . ;
      __SP_INIT = . ;
      . += 4;
    } > local_dmem :stack

    /* Labels of startup.S */
    __DATA_SRAM_ADDR       = ADDR(.data);
    __SDATA_SRAM_ADDR      = ADDR(.sdata);
    __DATA_SIZE            = SIZEOF(.data);
    __SDATA_SIZE           = SIZEOF(.sdata);
    __DATA_ROM_ADDR        = LOADADDR(.data);
    __SDATA_ROM_ADDR       = LOADADDR(.sdata);
    __SRAM_SIZE            = SRAM_SIZE;
    __SRAM_BASE_ADDR       = SRAM_BASE_ADDR;
    __LOCAL_DMEM_SIZE      = LOCALDMEM_SIZE;
    __LOCAL_DMEM_BASE_ADDR = LOCALDMEM_BASE_ADDR;
    __BSS_SIZE             = __BSS_END - __BSS_START;

    _SDA_BASE_  = ADDR(.sdata)  + 0x8000;
    _SDA2_BASE_ = ADDR(.sdata2) + 0x8000;
}
