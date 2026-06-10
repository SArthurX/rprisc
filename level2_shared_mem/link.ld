OUTPUT_ARCH( "riscv" )
ENTRY( _start )

SECTIONS
{
  /* QEMU virt RAM starts at 0x80000000 */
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

  /* Define stacks for each core */
  . = ALIGN(16);
  .stack : {
    stack0_start = .;
    . += 4096;
    stack0_end = .;
    
    stack1_start = .;
    . += 4096;
    stack1_end = .;
  }

  _end = .;
}
