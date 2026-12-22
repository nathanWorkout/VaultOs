ENTRY(_start)
KERNEL_VIRT_BASE = 0xFFFFFFFF80000000;
SECTIONS
{
    . = KERNEL_VIRT_BASE;
    kernel_virt_start = .;

    _text_start = .;
    .text ALIGN(4096) :
    {
        *(.text)
        *(.text.*)
    }
    . = ALIGN(4096);
    _text_end = .;

    _rodata_start = .;
    .rodata ALIGN(4096) :
    {
        *(.rodata)
        *(.rodata.*)
    }
    . = ALIGN(4096);
    _rodata_end = .;

        _data_start = .;
    .data ALIGN(4096) :
    {
        *(.data)
        *(.data.*)
        KEEP(*(.requests_start_marker))
        KEEP(*(.requests))
        KEEP(*(.requests_end_marker))
    }
    . = ALIGN(4096);
    _data_end = .;

    .tss ALIGN(4096) :
    {
        *(.tss)
        . = ALIGN(4096);
    }

    .gdt ALIGN(4096) :
    {
        *(.gdt)
        . = ALIGN(4096);
    }

    _bss_start = .;
    .bss ALIGN(4096) :
    {
        *(.bss)
        *(.bss.*)
        *(COMMON)
    }
    . = ALIGN(4096);
    _bss_end = .;

    kernel_virt_end = .;

    /DISCARD/ :
    {
        *(.eh_frame)
        *(.eh_frame_hdr)
        *(.comment)
        *(.note .note.*)
    }
}