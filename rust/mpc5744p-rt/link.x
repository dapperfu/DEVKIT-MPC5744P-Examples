/* Linker script of mpc5744p-rt for programs in flash.
 *
 * The memory layout and sections are those of the C examples
 * (MPC5744P/Linker_Files/57xx_flash.ld): boot header at 0x00FA0000, code and
 * constants from 0x01000000, data and bss in the 384 KiB SRAM, and the stack
 * in the core's 64 KiB local data memory. The runtime adds the INTC vector
 * table's default handlers (device.x, from the mpc5744p PAC) and the core
 * exception handlers (see asm/vectors.S).
 */

ENTRY(_start)

/* Pull the runtime's assembly (startup, vectors, boot header) out of its
   archive. */
EXTERN(_start VTABLE IVOR4_Handler __RCHW __RESET_VECTOR __INTERRUPTS)

PROVIDE(__HEAP_SIZE = 0);
PROVIDE(__STACK_SIZE = 4096);

SRAM_SIZE = 384K;
SRAM_BASE_ADDR = 0x40000000;
LOCALDMEM_SIZE = 64K;
LOCALDMEM_BASE_ADDR = 0x50800000;

MEMORY
{
    flash_rchw     : org = 0x00FA0000, len = 0x4
    cpu0_reset_vec : org = 0x00FA0004, len = 0x4
    m_text         : org = 0x01000000, len = 2048K
    m_data         : org = 0x40000000, len = 384K
    local_dmem     : org = 0x50800000, len = 64K
}

SECTIONS
{
    .rchw :
    {
        KEEP(*(.rchw))
    } > flash_rchw

    .cpu0_reset_vector :
    {
        KEEP(*(.cpu0_reset_vector))
    } > cpu0_reset_vec

    .startup : ALIGN(0x400)
    {
        __start = . ;
        *(.startup)
    } > m_text

    .core_exceptions_table : ALIGN(4096)
    {
        __IVPR_VALUE = . ;
        KEEP(*(.core_exceptions_table))
    } > m_text

    .intc_vector_table : ALIGN(4096)
    {
        KEEP(*(.intc_vector_table))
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

    .ctors :
    {
        __CTOR_LIST__ = .;
        KEEP (*(SORT(.ctors.*)))
        KEEP (*(.ctors))
        __CTOR_END__ = .;
    } > m_text

    .dtors :
    {
        __DTOR_LIST__ = .;
        KEEP (*(SORT(.dtors.*)))
        KEEP (*(.dtors))
        __DTOR_END__ = .;
    } > m_text

    .preinit_array :
    {
        PROVIDE_HIDDEN (__preinit_array_start = .);
        KEEP (*(.preinit_array*))
        PROVIDE_HIDDEN (__preinit_array_end = .);
    } > m_text

    .init_array :
    {
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP (*(SORT(.init_array.*)))
        KEEP (*(.init_array*))
        PROVIDE_HIDDEN (__init_array_end = .);
    } > m_text

    .fini_array :
    {
        PROVIDE_HIDDEN (__fini_array_start = .);
        KEEP (*(SORT(.fini_array.*)))
        KEEP (*(.fini_array*))
        PROVIDE_HIDDEN (__fini_array_end = .);
    } > m_text

    .rodata :
    {
        *(.rodata)
        *(.rodata.*)
        *(.got1)
    } > m_text

    /* The records of the XCP measurement and calibration variables
     * (xcp-server's #[measurement] and #[calibration]). Nothing in the
     * program refers to them: the A2L generator reads the section from the
     * ELF file. Empty, and so left out, in a program without XCP. */
    xcp_symbols :
    {
        KEEP (*(xcp_symbols))
    } > m_text

    .eh_frame_hdr : { *(.eh_frame_hdr) } > m_text
    .eh_frame     : { KEEP (*(.eh_frame)) } > m_text

    .data :
    {
        *(.data)
        *(.data.*)
        *(.got.plt)
        *(.got)
        *(.got2)
        *(.dynamic)
        *(.fixup)
        . = ALIGN(4);
    } > m_data AT>m_text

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
    } > m_data

    .stack (NOLOAD) : ALIGN(16)
    {
        __HEAP = . ;
        PROVIDE (_end = . );
        PROVIDE (end = . );
        . += __HEAP_SIZE ;
        __HEAP_END = . ;
        _stack_end = . ;
        . += __STACK_SIZE ;
        _stack_addr = . ;
        __SP_INIT = . ;
        . += 4;
    } > local_dmem

    /* Labels for copying initialised data from flash to RAM */
    __DATA_SRAM_ADDR  = ADDR(.data);
    __SDATA_SRAM_ADDR = ADDR(.sdata);
    __DATA_SIZE   = SIZEOF(.data);
    __SDATA_SIZE  = SIZEOF(.sdata);
    __DATA_ROM_ADDR  = LOADADDR(.data);
    __SDATA_ROM_ADDR = LOADADDR(.sdata);

    /* Labels used for initialising the SRAM and DMEM ECC */
    __SRAM_SIZE = SRAM_SIZE;
    __SRAM_BASE_ADDR = SRAM_BASE_ADDR;
    __LOCAL_DMEM_SIZE = LOCALDMEM_SIZE;
    __LOCAL_DMEM_BASE_ADDR = LOCALDMEM_BASE_ADDR;

    __BSS_SIZE = __BSS_END - __BSS_START;

    /* EABI small data area bases, loaded into r13 and r2 by startup.S */
    _SDA_BASE_  = ADDR(.sdata)  + 0x8000;
    _SDA2_BASE_ = ADDR(.sdata2) + 0x8000;

    /* The INTC software vector table, for INTC_IACKR0 */
    __INTC_VECTOR_TABLE = ADDR(.intc_vector_table);

    /DISCARD/ :
    {
        *(.ARM.exidx .ARM.exidx.* .ARM.extab.*)
    }
}

INCLUDE device.x
INCLUDE exceptions.x

ASSERT(VTABLE % 4096 == 0, "VTABLE (the IVPR target) must be 4 KiB aligned");
ASSERT(__INTC_VECTOR_TABLE % 4096 == 0, "the INTC vector table must be 4 KiB aligned");
ASSERT(SIZEOF(.intc_vector_table) == 734 * 4, "the INTC vector table must have 734 entries");
ASSERT(__RCHW == 0x00FA0000, "the boot header must be at 0x00FA0000");
