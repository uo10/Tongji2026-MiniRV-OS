OUTPUT_ARCH("riscv")
ENTRY(_start)

MEMORY
{
  ram (rwx) : ORIGIN = 0x80000000, LENGTH = 128M
}

PHDRS
{
  text PT_LOAD FLAGS(5);
  data PT_LOAD FLAGS(6);
}

SECTIONS
{
  . = ORIGIN(ram);
  __kernel_start = .;

  .text : ALIGN(16)
  {
    KEEP(*(.text.boot))
    KEEP(*(.text.memory.public))
    *(.text .text.*)
  } > ram :text

  .rodata : ALIGN(16)
  {
    *(.rodata .rodata.*)
  } > ram :text

  .data : ALIGN(16)
  {
    *(.data.boot)
    *(.data .data.*)
    *(.sdata .sdata.*)
  } > ram :data

  . = ALIGN(16);
  __bss_start = .;

  .bss (NOLOAD) : ALIGN(16)
  {
    *(.bss.boot_stacks)
    *(.bss .bss.*)
    *(.sbss .sbss.*)
    *(COMMON)
  } > ram :data

  . = ALIGN(8);
  __bss_end = .;
  __kernel_end = .;

  /DISCARD/ :
  {
    *(.comment)
    *(.eh_frame .eh_frame.*)
    *(.note .note.*)
  }
}

ASSERT(_start == 0x80000000, "kernel entry must be 0x80000000")
ASSERT((__bss_start & 7) == 0, "BSS start must be 8-byte aligned")
ASSERT((__bss_end & 7) == 0, "BSS end must be 8-byte aligned")
