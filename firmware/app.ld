/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FELUCCA memory map.
 * Code + constants execute in place from XIP (app.bin offset 0 = 0x02000120).
 * 0x01C00000..0x01C06000 holds .ram_text (code that must run while the flash
 * is busy: the flash driver), then .c1_text in it (the second core's waiting loop, bsp/chip/fm1_cpu1.h: an idle core 1 never
 * fetches from the flash); 0x01C06000..0x01C08000 stays for RAM-run debug.
 * RAM  : .data/.bss (72 KiB): what the audio and key-scan interrupts touch, small variables
 * POOL : big zero-initialised buffers (FX lines, canvases, the parts' engine memory, the main loop's work
 *        buffers), section .pool. The same SRAM: the RAM / POOL boundary only splits the budget (1.5: 96 / 336
 *        KiB -> 72 / 360 KiB); tools/build.py reads both lengths from here
 * STACKS with 256-byte guard bands; NOINIT survives resets and UBOOT entry.
 * 0x01C7FD50.. is reserved: boot_info, boot-state mailbox, vector table. */
MEMORY
{
    XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0x8DFBC
    RAMTEXT (rwx): ORIGIN = 0x01C00000, LENGTH = 0x6000
    RAM    (rwx) : ORIGIN = 0x01C08000, LENGTH = 72K
    POOL   (rw)  : ORIGIN = 0x01C1A000, LENGTH = 0x5A000
    NOINIT (rw)  : ORIGIN = 0x01C7C000, LENGTH = 0x3D50
}
SECTIONS
{
    /* Explicit roots for reset/entry, the vector table and hardware ISR wrappers.
     * The vector table contains absolute addresses consumed by the CPU, not by C relocations. */
    .text : { KEEP(*(.text.crt0)) KEEP(*(.text.fm1vec*)) KEEP(*(.text.isr*)) KEEP(*(.text.fm1_cpu1*))
              /* Public DSP bridge entry points are used by the audio callback in a later opt-in build. */
              KEEP(*(.text.ric_rings_set_project_state)) KEEP(*(.text.ric_rings_get_project_state))
              KEEP(*(.text.ric_rings_strummer_process)) KEEP(*(.text.ric_rings_process))
              KEEP(*(.text.ric_clouds_prepare)) KEEP(*(.text.ric_clouds_process))
              KEEP(*(.text.ric_clouds_set_params)) KEEP(*(.text.ric_clouds_get_params))
              KEEP(*(.text.ric_clouds_set_options)) KEEP(*(.text.ric_clouds_get_options))
              KEEP(*(.text.ric_clouds_set_state)) KEEP(*(.text.ric_clouds_get_state))
              KEEP(*(.text.ric_dsp_abi_version)) KEEP(*(.text.ric_dsp_construct))
              KEEP(*(.text.ric_dsp_init)) KEEP(*(.text.ric_dsp_get_sizes)) KEEP(*(.text.ric_dsp_link_anchor))
              *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > XIP
    .ram_text : { _rt_start = .; KEEP(*(.ram_text*)) . = ALIGN(4);
                  _c1_start = .; KEEP(*(.c1_text*)) . = ALIGN(4); _c1_end = .; _rt_end = .; } > RAMTEXT AT > XIP
    _rt_load = LOADADDR(.ram_text);
    .data : { . = ALIGN(4); _data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); _data_end = .; } > RAM AT > XIP
    _data_load = LOADADDR(.data);
    .bss (NOLOAD) : { _bss_start = .; KEEP(*(.bss.fm1_cpu1*)) *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    /* Pool storage includes the Rings/Clouds bridge objects and buffers. The
     * audio/render path and runtime-created objects are not all C link roots. */
    .pool (NOLOAD) : { _pool_start = .; KEEP(*(.pool*)) . = ALIGN(4); _pool_end = .; } > POOL
    /* Runtime vector table and reset-surviving hardware records are address-based. */
    .noinit (NOLOAD) : { KEEP(*(.noinit*)) } > NOINIT
    _guard0 = 0x01C74000; _ustack_lo = 0x01C74100; _ustack_top = 0x01C7A000;
    _guard1 = 0x01C7A000; _sstack_lo = 0x01C7A100; _sstack_top = 0x01C7C000;
    /DISCARD/ : { *(.comment) *(.note*) }
}
