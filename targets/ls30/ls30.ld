/* LS30 (MSP430FR2433): the firmware from the start of the main FRAM
 * (0xC400), the files (fstore.c) from its end (__storage) to the vectors
 * (0xFF80), the module's settings and the file directory in the
 * information FRAM (0x1800). */

OUTPUT_ARCH(msp430)
ENTRY(_reset)

MEMORY
{
	RAM   (wx) : ORIGIN = 0x2000, LENGTH = 0x1000
	FRAM  (rx) : ORIGIN = 0xC400, LENGTH = 0xFF80 - 0xC400
	VECT       : ORIGIN = 0xFF80, LENGTH = 0x80
}

SECTIONS
{
	.vectors : { KEEP(*(.vectors)) } > VECT

	/* only the simulator build (test/sim_test.sh) has this: its test
	 * input, at 0x4400, where the FR2433 has no memory but the
	 * simulator does */
	.sim 0x4400 : { KEEP(*(.sim)) }

	.text : {
		KEEP(*(.text.reset))
		*(.text .text.* .lower.text .lower.text.* .either.text .either.text.*)
		. = ALIGN(2);
	} > FRAM

	.rodata : {
		*(.rodata .rodata.* .const .const.* .lower.rodata .lower.rodata.* .either.rodata .either.rodata.*)
		. = ALIGN(2);
	} > FRAM

	.data : {
		__data_start = .;
		*(.data .data.* .lower.data .lower.data.* .either.data .either.data.*)
		. = ALIGN(2);
		__data_end = .;
	} > RAM AT > FRAM
	__data_load = LOADADDR(.data);

	.bss (NOLOAD) : {
		__bss_start = .;
		*(.bss .bss.* .lower.bss .lower.bss.* .either.bss .either.bss.* COMMON)
		. = ALIGN(2);
		__bss_end = .;
	} > RAM AT > RAM

	__stack = ORIGIN(RAM) + LENGTH(RAM);
	/* the files: from the end of the firmware to the vectors */
	__storage = ALIGN(LOADADDR(.data) + SIZEOF(.data), 16);

	ASSERT(0xFF80 - __storage >= 64, "no FRAM left for files")
	ASSERT(__stack - __bss_end >= 512, "less than 512 bytes of RAM left for the stack")

	/DISCARD/ : { *(.comment) *(.note .note.*) }
}
