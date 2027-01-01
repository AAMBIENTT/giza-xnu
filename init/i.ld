ENTRY(start) SECTIONS { . = 0x100004000; .text : { *(.text.start) *(.text*) *(.rodata*) } .data DATAADDR : { *(.data*) *(.bss*) } /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) } }
