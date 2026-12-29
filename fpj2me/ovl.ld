/* Linker script of the GUI overlay: one image at address 0 (text, read-only data, data), then bss. The loader puts it anywhere in RAM and
   adds the base to every address word listed in the file (see ovl_tool.py). */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
SECTIONS {
	. = 0;
	.text : {
		KEEP(*(.ovl_entry))
		*(.text .text.*)
		. = ALIGN(4);
		*(.rodata .rodata.*)
		. = ALIGN(8);
		*(.data .data.*)
		. = ALIGN(8);
	}
	.bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) . = ALIGN(8); }
	/DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) *(.ARM.attributes) }
}
