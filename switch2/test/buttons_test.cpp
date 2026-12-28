/* buttons_test <R_UI.WAD> <output folder>: the button pictures (gow3_buttons.h) over the game's own, as the renderer does
 * it, on every texture of the file: each one known, from its first level and from the ones below, and no other touched.
 *   g++ -std=gnu++20 -O2 -o buttons_test switch2/test/buttons_test.cpp */
#include <cstdio>
#include <string>
#include "../../switch/gpulib/shim/gow3_buttons.h"
int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 2;
    std::vector<uint8_t> wad;
    static uint8_t buf[1 << 20];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) wad.insert(wad.end(), buf, buf + n);
    std::fclose(f);
    int textures = 0, bad = 0, replaced[3] = {};
    const uint8_t magic[8] = {'D', 'D', 'S', ' ', 124, 0, 0, 0};
    for (size_t at = 0; at + 128 < wad.size(); at++) {
        if (std::memcmp(&wad[at], magic, 8)) continue;
        uint32_t h, w, mips;
        std::memcpy(&h, &wad[at + 12], 4), std::memcpy(&w, &wad[at + 16], 4), std::memcpy(&mips, &wad[at + 28], 4);
        const uint32_t block = !std::memcmp(&wad[at + 84], "DXT1", 4) ? 8 : 16;
        std::vector<std::vector<uint8_t>> levels;
        size_t from = at + 128;
        for (uint32_t l = 0; l < std::min(std::max(mips, 1u), 8u); l++) {
            const size_t size = size_t((std::max(w >> l, 1u) + 3) / 4) * ((std::max(h >> l, 1u) + 3) / 4) * block;
            levels.emplace_back(&wad[from], &wad[from] + size);
            from += size;
        }
        textures++;
        for (uint32_t skip = 0; skip < 3 && skip < levels.size(); skip++) {
            auto l = std::vector<std::vector<uint8_t>>(levels.begin() + skip, levels.end());
            const auto before = l;
            const bool yes = Gow3Buttons::Replace(std::max(w >> skip, 1u), std::max(h >> skip, 1u), block, l);
            replaced[skip] += yes;
            for (size_t i = 0; i < l.size(); i++) bad += l[i].size() != before[i].size();
            bad += yes == (l == before);
            if (!yes || skip) continue;
            std::vector<uint8_t> out(&wad[at], &wad[at] + 128);
            for (auto& v : l) out.insert(out.end(), v.begin(), v.end());
            const std::string name = std::string(argv[2]) + "/" + std::to_string(textures - 1) + ".dds";
            if (std::FILE* o = std::fopen(name.c_str(), "wb")) std::fwrite(out.data(), 1, out.size(), o), std::fclose(o);
        }
    }
    std::printf("%d textures, replaced %d (from the second level %d, the third %d), %d wrong\n", textures, replaced[0], replaced[1], replaced[2], bad);
    return bad || replaced[0] != int(std::size(Gow3Buttons::kButtonPictures));
}
