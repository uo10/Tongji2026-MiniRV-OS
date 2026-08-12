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

  .text ALIGN(4096) :
  {
    __text_start = .;
    KEEP(*(.text.boot))
    KEEP(*(.text.memory.public))
    KEEP(*(.text.vm.public))
    KEEP(*(.text.sync.public))
    KEEP(*(.text.interrupt.public))
    KEEP(*(.text.klog.public))
    KEEP(*(.text.trap.public))
    KEEP(*(.text.trap.user.public))
    KEEP(*(.text.trap.vector))
    KEEP(*(.text.syscall.public))
    KEEP(*(.text.process.public))
    KEEP(*(.text.scheduler.public))
    KEEP(*(.text.scheduler.context))
    . = ALIGN(4096);
    __trampoline_start = .;
    KEEP(*(.text.trampoline))
    __trampoline_code_end = .;
    . = __trampoline_start + 4096;
    __trampoline_end = .;
    *(.text .text.*)
    __text_end = .;
  } > ram :text

  .rodata ALIGN(4096) :
  {
    __rodata_start = .;
    *(.rodata .rodata.*)
    __rodata_end = .;
  } > ram :text

  .data ALIGN(4096) :
  {
    __data_start = .;
    *(.data.boot)
    *(.data .data.*)
    *(.sdata .sdata.*)
    __data_end = .;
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

  . = ALIGN(4096);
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
ASSERT((__text_start & 4095) == 0, "text must be page aligned")
ASSERT((__trampoline_start & 4095) == 0,
       "trampoline must be page aligned")
ASSERT(__trampoline_code_end <= __trampoline_end,
       "trampoline must fit in one page")
ASSERT((__trampoline_end - __trampoline_start) == 4096,
       "trampoline page must be exactly one page")
ASSERT((__rodata_start & 4095) == 0, "rodata must be page aligned")
ASSERT((__data_start & 4095) == 0, "data must be page aligned")
ASSERT((__kernel_end & 4095) == 0, "kernel end must be page aligned")
