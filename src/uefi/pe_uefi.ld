ENTRY(efi_main)

SECTIONS
{
  . = 0x140000000;

  .text : ALIGN(0x1000)
  {
    *(.text*)
  }

  .rdata : ALIGN(0x1000)
  {
    *(.rdata*)
    *(.rodata*)
  }

  .data : ALIGN(0x1000)
  {
    *(.data*)
    *(.bss*)
    *(COMMON)
  }

  .reloc : ALIGN(0x1000)
  {
    *(.reloc)
  }

  /DISCARD/ :
  {
    *(.comment)
    *(.note*)
    *(.eh_frame)
  }
}
