/* The pixel stages' GLSL made cheaper for the Switch 2's GPU, on its way to the compiler (gow3_glsl_opt.cpp) */
#pragma once
#include <string>
namespace Gow3Opt {
/* the Gow3Draw block's tail: 1 / size of the T# of texture units 0 to InverseSizes - 1, after gow3_base_instance */
constexpr unsigned InverseSizes = 15, InverseSizeOffset = 32 * 16 + 16, DrawBlockBytes = InverseSizeOffset + InverseSizes * 16;
struct Counts {
    int decodes = 0, exact = 0, sizes = 0, selects = 0, squares = 0, samples = 0;
    bool fin = false;
};
/* A module is still named by the source it was translated from: the result is the same picture, so the names in the
 * translation cache stay good. Returns whether anything changed. */
bool OptimizePixel(std::string& glsl, Counts* counts = nullptr);
} // namespace Gow3Opt
