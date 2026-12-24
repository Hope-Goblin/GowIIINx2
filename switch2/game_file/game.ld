/* The game file's image: code, read-only data, data. Three segments, as elf2nro wants them */
OUTPUT_ARCH(aarch64)
ENTRY(_start)
PHDRS { code PT_LOAD FLAGS(5); rodata PT_LOAD FLAGS(4); data PT_LOAD FLAGS(6); dyn PT_DYNAMIC; }
SECTIONS {
    . = 0;
    .text : { KEEP(*(.crt0)) *(.text .text.*) } :code
    .plt : { *(.plt) *(.iplt) } :code
    . = ALIGN(0x1000);
    .rodata : { *(.rodata .rodata.*) } :rodata
    .hash : { *(.hash) } :rodata
    .gnu.hash : { *(.gnu.hash) } :rodata
    .dynsym : { *(.dynsym) } :rodata
    .dynstr : { *(.dynstr) } :rodata
    .rela.dyn : { *(.rela.dyn) *(.rela.data* .rela.got .rela.bss*) } :rodata
    .rela.plt : { *(.rela.plt) *(.rela.iplt) } :rodata
    .note.gnu.build-id : { *(.note.gnu.build-id) } :rodata
    . = ALIGN(0x1000);
    .data.rel.ro : { *(.data.rel.ro .data.rel.ro.*) } :data
    .dynamic : { *(.dynamic) } :data :dyn
    .got : { *(.got) *(.got.plt) } :data
    .data : { *(.data .data.*) . = ALIGN(16); } :data
    .bss (NOLOAD) : ALIGN(16) { *(.dynbss) *(.bss .bss.*) *(COMMON) . = ALIGN(8); } :data
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note.GNU-stack) *(.gnu.version*) }
}
