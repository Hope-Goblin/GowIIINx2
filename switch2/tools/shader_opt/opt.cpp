// opt <in.glsl> <out.glsl>: gow3_glsl_opt.cpp on one file, on a PC
#include "../../../switch/gpulib/shim/gow3_glsl_opt.h"
#include <cstdio>
#include <fstream>
#include <sstream>
int main(int argc, char** argv) {
    if (argc < 3) return 1;
    std::ifstream in(argv[1]);
    std::stringstream text;
    text << in.rdbuf();
    std::string s = text.str();
    Gow3Opt::Counts n;
    Gow3Opt::OptimizePixel(s, &n);
    std::ofstream(argv[2]) << s;
    std::printf("%s: %d decodes, %d exact, %d sizes, %d selects, %d squares, %d loops%s\n", argv[1], n.decodes, n.exact, n.sizes, n.selects, n.squares, n.samples, n.fin ? ", coordinates" : "");
}
