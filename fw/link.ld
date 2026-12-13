/* NEXTDOSVAULT control CPU: 52 KB block RAM at 0 */
MEMORY { RAM (rwx) : ORIGIN = 0x00000000, LENGTH = 52K }
SECTIONS {
	.text : { KEEP(*start.o(.text.start)) *(.text*) *(.rodata*) *(.srodata*) } > RAM
	.data : { . = ALIGN(4); *(.data*) *(.sdata*) . = ALIGN(4); } > RAM
	.bss (NOLOAD) : { . = ALIGN(4); __bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
	__stack_top = ORIGIN(RAM) + LENGTH(RAM);
	/* (the stack's room is checked by build.py) */
	/DISCARD/ : { *(.comment) *(.riscv.attributes) *(.eh_frame*) }
}