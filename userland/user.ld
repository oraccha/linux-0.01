/* Linux 0.01 loads text+data contiguously at virtual address 0. */
ENTRY(_start)
SECTIONS
{
	. = 0;
	.text : { *(.text .text.*) *(.rodata .rodata.*) }
	.data : { *(.data .data.*) }
	_edata = .;
	.bss : { *(.bss .bss.*) *(COMMON) }
	_end = .;
	/DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) }
}
