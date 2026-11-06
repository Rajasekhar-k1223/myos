OUTPUT_FORMAT("elf64-x86-64", "elf64-x86-64", "elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start64)

SECTIONS
{
  /* Physical load address: 16 MiB */
  . = 0x01000000;

  _kernel_start = .;

  .text : ALIGN(4096)
  {
    *(.text.boot)
    *(.text)
    *(.text.*)
  }

  .rodata : ALIGN(4096)
  {
    *(.rodata)
    *(.rodata.*)
  }

  .data : ALIGN(4096)
  {
    *(.data)
    *(.data.*)
  }

  .bss : ALIGN(4096)
  {
    _bss_start = .;
    *(COMMON)
    *(.bss)
    *(.bss.*)
    . = ALIGN(8);
    _bss_end = .;
  }

  . = ALIGN(4096);
  _kernel_end = .;

  /DISCARD/ :
  {
    *(.comment)
    *(.eh_frame)
    *(.note.*)
  }
}

