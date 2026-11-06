OUTPUT_FORMAT("elf64-x86-64", "elf64-x86-64", "elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)
ENTRY(efi_main)

SECTIONS
{
  . = 0;
  ImageBase = .;

  . = 0x1000;

  .text : ALIGN(4096)
  {
    *(.text)
    *(.text.*)
    *(.gnu.linkonce.t.*)
  }

  . = ALIGN(4096);
  .data :
  {
    *(.rodata*)
    *(.got.plt)
    *(.got)
    *(.data*)
    *(.sdata)
    *(.sbss)
    *(.bss)
    *(COMMON)
  }

  . = ALIGN(4096);
  .reloc :
  {
    *(.reloc)
  }

  . = ALIGN(4096);
  .dynamic : { *(.dynamic) }

  . = ALIGN(4096);
  .rela :
  {
    *(.rela*)
  }

  . = ALIGN(4096);
  .dynsym : { *(.dynsym) }

  . = ALIGN(4096);
  .dynstr : { *(.dynstr) }

  /DISCARD/ :
  {
    *(.eh_frame)
    *(.note.GNU-stack)
    *(.comment)
  }
}
