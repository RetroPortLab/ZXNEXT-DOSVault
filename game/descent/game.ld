/* NEXTDOSVAULT: a game program, in the 4 MB SRAM from address 0 */
OUTPUT_ARCH(riscv)
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0, LENGTH = 4M }
SECTIONS {
	.header : { KEEP(*(.header)) } > RAM
	ASSERT(. == 0x800, "the header is not 2 KB")
	.text : { *(.text.start) *(.text .text.*) } > RAM
	.rodata : { . = ALIGN(4); *(.rodata .rodata.* .srodata .srodata.*) } > RAM
	__ro_end = ALIGN(4);                /* (0.57: ngame.c sums the code and constants up to here) */
	.data : { . = ALIGN(4); *(.data .data.*) __global_pointer$ = . + 0x800; *(.sdata .sdata.*) . = ALIGN(4); } > RAM
	.init_array : { __init_array_start = .; KEEP(*(.init_array .init_array.* .ctors .ctors.*)) __init_array_end = .; } > RAM
	/* (the engine has static constructors: next_main.cpp calls them) */
	__image_bytes = .;
	.bss (NOLOAD) : { . = ALIGN(4); __bss_start = .; *(.sbss .sbss.* .bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > RAM
	/* the heap grows from here to 128 KB below the top, the stack's room */
	__heap_start = ALIGN(16);
	__stack_top = ORIGIN(RAM) + LENGTH(RAM);
	__heap_end = __stack_top - 128K;
	/* the Pi's memory (next/pi_pager.v): what the engine's NEXT_IN_PI puts there; it starts as zeros */
	.paged 0x01000000 (NOLOAD) : { __paged_start = .; *(.paged) . = ALIGN(4096); __paged_end = .; }
	/DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note*) *(.eh_frame*) }
}
