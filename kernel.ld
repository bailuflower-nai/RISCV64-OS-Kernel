ENTRY(boot)

KERNEL_OFFSET = 0xffffffc000000000;

SECTIONS{
    . = 0x80200000;
    
    .boot : {
        *(.text.boot.entry)
        *(.text.boot)
        *(.rodata.boot)
        *(.data.boot)
        *(.bss.boot)
    }

    . = ALIGN(4096);

    . += KERNEL_OFFSET;

    _text_top = .;

    .text : AT(ADDR(.text) - KERNEL_OFFSET){
        *(.text .text.*)
    }

    . = ALIGN(4096);

    _text_end = .;

    _rodata_top = .;

    .rodata : AT(ADDR(.rodata) - KERNEL_OFFSET){
        *(.rodata .rodata.*)
    }

    . = ALIGN(4096);

    _rodata_end = .;

    _data_top = .;

    .data : AT(ADDR(.data) - KERNEL_OFFSET){
        *(.data .data.*)
    }

    .bss : AT(ADDR(.bss) - KERNEL_OFFSET){
        . = ALIGN(8);
        _bss = .;
        _bss_pa = . - KERNEL_OFFSET;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        _bss_end = .;
        _bss_end_pa = . - KERNEL_OFFSET;
    }

    . = ALIGN(16);

    _stack_end = .;
    . += 16*1024;
    _stack_top = .;

    _stack_top_pa = . - KERNEL_OFFSET;

    . = ALIGN(4096);

    _kernel_end = .;

    _kernel_end_pa = . - KERNEL_OFFSET;
}