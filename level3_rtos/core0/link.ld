OUTPUT_ARCH( "riscv" )
ENTRY( _start )

SECTIONS
{
  /* Core 0 starts at 0x80000000 */
  . = 0x80000000;

  .text : {
    *(.init)
    *(.text .text.*)
  }

  .rodata : {
    *(.rodata .rodata.*)
  }

  .data : {
    *(.data .data.*)
  }

  .bss : {
    _bss_start = .;
    *(.bss .bss.*)
    *(COMMON)
    _bss_end = .;
  }

  . = ALIGN(16);
  .stack : {
    stack0_start = .;
    . += 4096;
    stack0_end = .;
  }

  _end = .;
}
