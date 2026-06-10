OUTPUT_ARCH( "riscv" )
ENTRY( _start )

SECTIONS
{
  /* Core 1 starts at 0x80200000 to keep it separate from Core 0 */
  . = 0x80200000;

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
    stack1_start = .;
    . += 4096;
    stack1_end = .;
  }

  _end = .;
}
