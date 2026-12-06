/* Linker script of mpc5744p-rt for programs loaded into SRAM by a debugger
 * (the "ram" feature; the C examples' RAM=1 build).
 *
 * The layout is that of MPC5744P/Linker_Files/57xx_ram.ld: everything in the
 * 384 KiB SRAM from 0x40000000, the stack in the local data memory, and no
 * boot header. startup.S initialises the ECC of the SRAM after .bss only, so
 * the loaded program survives.
 */

ENTRY(_start)

EXTERN(_start VTABLE IVOR4_Handler __INTERRUPTS)

PROVIDE(__HEAP_SIZE = 0);
PROVIDE(__STACK_SIZE = 4096);

SRAM_SIZE = 384K;
SRAM_BASE_ADDR = 0x40000000;
LOCALDMEM_SIZE = 64K;
LOCALDMEM_BASE_ADDR = 0x50800000;

MEMORY
{
    SRAM       : org = 0x40000000, len = 384K
    local_dmem : org = 0x50800000, len = 64K
}

SECTIONS
{
    .startup : ALIGN(0x400)
    {
        __start = . ;
        *(.startup)
    } > SRAM

    .core_exceptions_table : ALIGN(4096)
    {
        __IVPR_VALUE = . ;
        KEEP(*(.core_exceptions_table))
    } > SRAM

    .intc_vector_table : ALIGN(4096)
    {
        KEEP(*(.intc_vector_table))
    } > SRAM

    .text :
    {
        *(.text.startup)
        *(.text)
        *(.text.*)
        KEEP (*(.init))
        KEEP (*(.fini))
        . = ALIGN(16);
    } > SRAM

    .ctors :
    {
        __CTOR_LIST__ = .;
        KEEP (*(SORT(.ctors.*)))
        KEEP (*(.ctors))
        __CTOR_END__ = .;
    } > SRAM

    .dtors :
    {
        __DTOR_LIST__ = .;
        KEEP (*(SORT(.dtors.*)))
        KEEP (*(.dtors))
        __DTOR_END__ = .;
    } > SRAM

    .preinit_array :
    {
        PROVIDE_HIDDEN (__preinit_array_start = .);
        KEEP (*(.preinit_array*))
        PROVIDE_HIDDEN (__preinit_array_end = .);
    } > SRAM

    .init_array :
    {
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP (*(SORT(.init_array.*)))
        KEEP (*(.init_array*))
        PROVIDE_HIDDEN (__init_array_end = .);
    } > SRAM

    .fini_array :
    {
        PROVIDE_HIDDEN (__fini_array_start = .);
        KEEP (*(SORT(.fini_array.*)))
        KEEP (*(.fini_array*))
        PROVIDE_HIDDEN (__fini_array_end = .);
    } > SRAM

    .rodata :
    {
        *(.rodata)
        *(.rodata.*)
        *(.got1)
    } > SRAM

    /* The records of the XCP measurement and calibration variables
     * (xcp-server's #[measurement] and #[calibration]). Nothing in the
     * program refers to them: the A2L generator reads the section from the
     * ELF file. Empty, and so left out, in a program without XCP. */
    xcp_symbols :
    {
        KEEP (*(xcp_symbols))
    } > SRAM

    .sdata2 :
    {
        *(.sdata2)
        *(.sdata2.*)
    } > SRAM

    .sbss2 :
    {
        *(.sbss2)
        *(.sbss2.*)
    } > SRAM

    .eh_frame_hdr : { *(.eh_frame_hdr) } > SRAM
    .eh_frame     : { KEEP (*(.eh_frame)) } > SRAM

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
    } > SRAM

    .sdata :
    {
        *(.sdata)
        *(.sdata.*)
    } > SRAM

    __BSS_START = .;
    .sbss (NOLOAD) :
    {
        *(.sbss)
        *(.sbss.*)
    } > SRAM

    .bss (NOLOAD) :
    {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    } > SRAM
    __BSS_END = .;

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

    __DATA_SRAM_ADDR  = ADDR(.data);
    __SDATA_SRAM_ADDR = ADDR(.sdata);
    __DATA_SIZE   = SIZEOF(.data);
    __SDATA_SIZE  = SIZEOF(.sdata);
    __DATA_ROM_ADDR  = LOADADDR(.data);
    __SDATA_ROM_ADDR = LOADADDR(.sdata);

    /* Initialise the SRAM ECC from .bss on: below it is the loaded program */
    __SRAM_SIZE = SRAM_SIZE - (__BSS_START - SRAM_BASE_ADDR);
    __SRAM_BASE_ADDR = __BSS_START;
    __LOCAL_DMEM_SIZE = LOCALDMEM_SIZE;
    __LOCAL_DMEM_BASE_ADDR = LOCALDMEM_BASE_ADDR;

    __BSS_SIZE = __BSS_END - __BSS_START;

    _SDA_BASE_  = ADDR(.sdata)  + 0x8000;
    _SDA2_BASE_ = ADDR(.sdata2) + 0x8000;

    __INTC_VECTOR_TABLE = ADDR(.intc_vector_table);
}

INCLUDE device.x
INCLUDE exceptions.x

ASSERT(VTABLE % 4096 == 0, "VTABLE (the IVPR target) must be 4 KiB aligned");
ASSERT(__INTC_VECTOR_TABLE % 4096 == 0, "the INTC vector table must be 4 KiB aligned");
ASSERT(SIZEOF(.intc_vector_table) == 734 * 4, "the INTC vector table must have 734 entries");
