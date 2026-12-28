/* The Switch's button pictures (launcher option "Button pictures", gow3_nx.ini button_pictures): the game draws every
 * button prompt, the quick time events' too, from a few textures of R_UI.WAD. They are known by a checksum as they are
 * loaded, and the pictures drawn by switch2/tools/buttons/make_buttons.py go over them, in the same size and format. The
 * game's files, its memory and what each button does stay as they are. */
#ifndef GOW3_BUTTONS_H
#define GOW3_BUTTONS_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace Gow3Buttons {

struct ButtonPicture {
    uint16_t width, height; /* of the whole texture */
    uint8_t block;          /* bytes per 4x4 block: 8 BC1, 16 BC3 */
    uint64_t sums[3];       /* of the game's levels 0, 1 and 2; 0: none */
    uint16_t parts;         /* its entries in kButtonParts */
};
struct ButtonPart {
    uint8_t level;
    uint16_t x, y, w, h; /* in blocks */
    uint32_t at;         /* in kButtonBlocks */
};
#include "gow3_buttons_data.inc"

inline uint64_t Checksum(const uint8_t* data, size_t size) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i + 8 <= size; i += 8) {
        uint64_t v;
        std::memcpy(&v, data + i, 8);
        h = (h ^ v) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    return h;
}

/* levels: tightly packed rows of blocks, the first one width x height (a lower level of the game's may come first).
 * True when it was one of the button pictures. */
inline bool Replace(uint32_t width, uint32_t height, uint32_t block, std::vector<std::vector<uint8_t>>& levels) {
    if (levels.empty()) return false;
    uint64_t sum = 0;
    const ButtonPart* part = kButtonParts;
    for (const ButtonPicture& p : kButtonPictures) {
        const ButtonPart* const parts = part;
        part += p.parts;
        if (block != p.block) continue;
        for (uint32_t first = 0; first < 3 && p.sums[first]; first++) {
            if (width != uint32_t(p.width) >> first || height != uint32_t(p.height) >> first) continue;
            if (levels[0].size() != size_t((width + 3) / 4) * ((height + 3) / 4) * block) return false;
            if (!sum) sum = Checksum(levels[0].data(), levels[0].size());
            if (sum != p.sums[first]) continue;
            for (const ButtonPart* q = parts; q != part; q++) {
                if (q->level < first || q->level - first >= levels.size()) continue;
                std::vector<uint8_t>& out = levels[q->level - first];
                const size_t pitch = (std::max(uint32_t(p.width) >> q->level, 1u) + 3) / 4;
                if (out.size() < ((size_t(q->y) + q->h - 1) * pitch + q->x + q->w) * block) continue;
                const uint64_t* in = kButtonBlocks + q->at;
                uint64_t left = 0;
                for (uint32_t y = 0; y < q->h; y++)
                    for (uint32_t x = 0; x < q->w; x++) {
                        if (!left) left = *in++;
                        std::memcpy(out.data() + ((size_t(q->y) + y) * pitch + q->x + x) * block, in, block);
                        if (!--left) in += block / 8;
                    }
            }
            return true;
        }
    }
    return false;
}

} // namespace Gow3Buttons
#endif
