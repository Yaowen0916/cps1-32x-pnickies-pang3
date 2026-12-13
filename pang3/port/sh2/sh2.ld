OUTPUT_ARCH(sh)
ENTRY(_master_start)
MEMORY
{
  lo  (rwx) : ORIGIN = 0x06001000, LENGTH = 0x7000
  rom (rx)  : ORIGIN = 0x02158000, LENGTH = 0xCA000
}
SECTIONS
{
  .vectors : { KEEP(*(.vectors)) } > lo
  .text : { *crt0.o(.text) *main.o(.text .text.*) *pwm.o(.text .text.*) *render.o(.text .text.*) *libgcc.a:*(.text .text.*) } > lo
  .rodata : { *main.o(.rodata .rodata.*) *pwm.o(.rodata .rodata.*) *render.o(.rodata .rodata.*) *libgcc.a:*(.rodata .rodata.*) } > lo
  .data : { *(.data) *(.data.*) . = ALIGN(4); } > lo
  .bss (NOLOAD) : { __bss_start = .; *(.bss) *(.bss.*) *(COMMON) . = ALIGN(4); __bss_end = .; } > lo
  .rom : { *prog.o(.text .text.* .rodata .rodata.*) } > rom
}
