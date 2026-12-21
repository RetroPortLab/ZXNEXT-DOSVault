/* NEXTDOSVAULT: Quake, in the SRAM's first 2 MB, with its stack and the C library's heap;
   the second 2 MB are the pager's pool (next_quake.c), or the hunk without the Pi */
OUTPUT_ARCH(riscv)
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0, LENGTH = 2M }
SECTIONS {
	.header : { KEEP(*(.header)) } > RAM
	ASSERT(. == 0x800, "the header is not 2 KB")
	.text : { *(.text.start) *(.text .text.*) } > RAM
	.rodata : { . = ALIGN(4); *(.rodata .rodata.* .srodata .srodata.*) } > RAM
	__ro_end = ALIGN(4);                /* (0.57: ngame.c sums the code and constants up to here) */
	.data : { . = ALIGN(4); *(.data .data.*) __global_pointer$ = . + 0x800; *(.sdata .sdata.*) . = ALIGN(4); } > RAM
	.init_array : { KEEP(*(.init_array .init_array.* .ctors .ctors.*)) } > RAM
	ASSERT(SIZEOF(.init_array) == 0, "a static constructor: nothing would call it")
	__image_bytes = .;
	.bss (NOLOAD) : { . = ALIGN(4); __bss_start = .; *(.sbss .sbss.* .bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; } > RAM
	/* the heap grows from here to 64 KB below the top, the stack's room */
	__heap_start = ALIGN(16);
	__stack_top = ORIGIN(RAM) + LENGTH(RAM);
	__heap_end = __stack_top - 64K;
	/DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note*) *(.eh_frame*) }
}
