/* SPDX-License-Identifier: MIT
 * Copyright (c) 2024-2026 David Verbree and a653_micro_os contributors
 */

/*
 * Bare-metal memory layout for the QEMU virt machine.
 * The image is loaded into RAM at 0x40000000 with entry point _boot.
 */

_STACK_SIZE = DEFINED(_STACK_SIZE) ? _STACK_SIZE : 4096;
_EL0_STACK_SIZE = DEFINED(_EL0_STACK_SIZE) ? _EL0_STACK_SIZE : 16384;
_EL1_STACK_SIZE = DEFINED(_EL1_STACK_SIZE) ? _EL1_STACK_SIZE : 16384;
_EL2_STACK_SIZE = DEFINED(_EL2_STACK_SIZE) ? _EL2_STACK_SIZE : 4096;
_STACK_GUARD_SIZE = DEFINED(_STACK_GUARD_SIZE) ? _STACK_GUARD_SIZE : 256;

RAM_SIZE = 0x40000000;

MEMORY
{
    ram (rwx) : ORIGIN = 0x40000000, LENGTH = RAM_SIZE
}

ENTRY(_boot)

SECTIONS
{
    . = ORIGIN(ram);

    .text : {
        KEEP(*(.boot))
        /* VBAR_EL1 requires the vector table to be aligned to 2 KiB. */
        . = ALIGN(2048);
        KEEP(*(.vectors))
        *(.text .text.*)
        *(.gnu.linkonce.t.*)
        *(.glue_7)
        *(.glue_7t)
    } > ram

    .rodata (ALIGN(64)) : {
        __rodata_start = .;
        *(.rodata .rodata.*)
        *(.gnu.linkonce.r.*)
        __rodata_end = .;
    } > ram

    .data (ALIGN(64)) : {
        __data_start = .;
        *(.sdata .sdata.*)
        *(.data .data.*)
        *(.gnu.linkonce.d.*)
        *(.got)
        __data_end = .;
    } > ram

    .sbss (NOLOAD) : {
        . = ALIGN(64);
        __sbss_start = .;
        *(.sbss .sbss.*)
        *(.gnu.linkonce.sb.*)
        . = ALIGN(64);
        __sbss_end = .;
    } > ram

    .bss (NOLOAD) : {
        . = ALIGN(64);
        __bss_start__ = .;
        *(.bss .bss.*)
        *(.gnu.linkonce.b.*)
        *(COMMON)
        . = ALIGN(64);
        __bss_end__ = .;
    } > ram

    /* Translation tables are initialized by boot.S before MMU enable and must
     * not be zeroed by crt0 after the MMU is on. */
    .mmu_tables (NOLOAD) : {
        . = ALIGN(4096);
        *(.mmu_tables)
        . = ALIGN(4096);
    } > ram

    /*
     * Exception stacks with guard bands.  Stacks grow downward toward their
     * `_elX_stack_end` symbols; the guard region sits immediately below the
     * usable stack so overflow lands in reserved space instead of adjacent
     * data.  No heap allocator is currently implemented.
     */
    .stack (NOLOAD) : {
        . = ALIGN(64);
        __el3_stack_guard_start = .;
        . += _STACK_GUARD_SIZE;
        _el3_stack_end = .;
        . += _STACK_SIZE;
        . = ALIGN(64);
        __el3_stack = .;

        __el2_stack_guard_start = .;
        . += _STACK_GUARD_SIZE;
        _el2_stack_end = .;
        . += _EL2_STACK_SIZE;
        . = ALIGN(64);
        __el2_stack = .;

        __el1_stack_guard_start = .;
        . += _STACK_GUARD_SIZE;
        _el1_stack_end = .;
        . += _EL1_STACK_SIZE;
        . = ALIGN(64);
        __el1_stack = .;

        __el0_stack_guard_start = .;
        . += _STACK_GUARD_SIZE;
        _el0_stack_end = .;
        . += _EL0_STACK_SIZE;
        . = ALIGN(64);
        __el0_stack = .;
    } > ram

    ASSERT(_STACK_SIZE >= 2048, "EL3 stack is too small")
    ASSERT(_EL2_STACK_SIZE >= 2048, "EL2 stack is too small")
    ASSERT(_EL1_STACK_SIZE >= 4096, "EL1 handler/main stack is too small")
    ASSERT(_EL0_STACK_SIZE >= 4096, "EL0 stack is too small")
    ASSERT(_STACK_GUARD_SIZE >= 64, "stack guard region is too small")

    /DISCARD/ : {
        *(.interp)
        *(.dynamic)
        *(.dynsym)
        *(.dynstr)
        *(.gnu.hash)
        *(.gnu.version*)
        *(.rela*)
        *(.note*)
        *(.comment)
    }

    _end = .;
}
