/* The game file's relocations, on their own so that a PC can check them too (switch2/game_file/check.c) */
#include <elf.h>
#include <stdint.h>
#include <string.h>
#include "../include/game_file.h"
enum { GF_ABS64 = 257, GF_GLOB_DAT = 1025, GF_JUMP_SLOT = 1026, GF_RELATIVE = 1027 }; /* R_AARCH64_* */
/* image: `size` bytes with the BSS, its data writable. find: the address of a name, 0 unknown. Returns NULL, or what is wrong
 * (*missing: the name nobody has) */
static const char *game_file_relocate(uint8_t *image, uint64_t size, uint64_t base, uint64_t (*find)(const char *name), const char **missing) {
    GameFileStart start;
    *missing = NULL;
    memcpy(&start, image + 0x80, sizeof(start));
    if (start.magic != GOW3_GAME_MAGIC || start.dynamic >= size || start.info + sizeof(GameFileInfo) > size) return "not a game file";
    uint64_t rela = 0, rela_size = 0, plt = 0, plt_size = 0, symbols = 0, strings = 0;
    for (const Elf64_Dyn *d = (const Elf64_Dyn *)(image + start.dynamic); (uint64_t)((const uint8_t *)(d + 1) - image) <= size && d->d_tag != DT_NULL; d++) {
        const uint64_t v = d->d_un.d_val;
        if (d->d_tag == DT_RELA) rela = v;
        else if (d->d_tag == DT_RELASZ) rela_size = v;
        else if (d->d_tag == DT_JMPREL) plt = v;
        else if (d->d_tag == DT_PLTRELSZ) plt_size = v;
        else if (d->d_tag == DT_SYMTAB) symbols = v;
        else if (d->d_tag == DT_STRTAB) strings = v;
    }
    if (!symbols || !strings || rela + rela_size > size || plt + plt_size > size || strings >= size) return "damaged";
    for (int part = 0; part < 2; part++) {
        const Elf64_Rela *r = (const Elf64_Rela *)(image + (part ? plt : rela));
        for (uint64_t n = (part ? plt_size : rela_size) / sizeof(*r); n--; r++) {
            const uint32_t type = (uint32_t)ELF64_R_TYPE(r->r_info);
            if (r->r_offset + 8 > size) return "damaged";
            uint64_t value;
            if (type == GF_RELATIVE) value = base + (uint64_t)r->r_addend;
            else if (type == GF_ABS64 || type == GF_GLOB_DAT || type == GF_JUMP_SLOT) {
                const uint64_t at = symbols + ELF64_R_SYM(r->r_info) * sizeof(Elf64_Sym);
                if (at + sizeof(Elf64_Sym) > size) return "damaged";
                const Elf64_Sym *s = (const Elf64_Sym *)(image + at);
                if (s->st_shndx != SHN_UNDEF) value = base + s->st_value;
                else {
                    const char *name = (const char *)(image + strings + s->st_name);
                    if (!(value = find(name))) {
                        *missing = name;
                        return "asks for something this version does not have";
                    }
                }
                value += (uint64_t)r->r_addend;
            } else return "damaged";
            memcpy(image + r->r_offset, &value, 8);
        }
    }
    return NULL;
}
