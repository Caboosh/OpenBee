/* The 20 KB below 0x08005000 is SpeedyBee's bootloader. Our saved settings start at 0x08018000. Stay between them. */
MEMORY { FLASH (rx) : ORIGIN = 0x08005000, LENGTH = 76K
         RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 31K }
_stack = ORIGIN(RAM) + LENGTH(RAM);
ENTRY(reset)
SECTIONS {
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .data : { _data = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  _ldata = LOADADDR(.data);
  .bss : { _bss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) }
}
