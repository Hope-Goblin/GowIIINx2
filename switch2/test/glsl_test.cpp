// PC test of the shader route: SPIR-V (as shadPS4's recompiler makes it) -> SPIRV-Cross with gow3_shader.cpp's options ->
// the renderer's own edits that matter here -> VulkanGlsl. The script beside it compiles the result to a DKSH.
//   glsl_test in.spv out.glsl
#include "../drako/uam_glsl_sw2.hpp"
#include "spirv_glsl.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
static void All(std::string& s, const std::string& a, const std::string& b) {
    for (size_t at = s.find(a); at != std::string::npos; at = s.find(a, at + b.size())) s.replace(at, a.size(), b);
}
int main(int argc, char** argv) {
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<char> raw((std::istreambuf_iterator<char>(f)), {});
    std::string s;
    if (std::strstr(argv[1], ".glsl")) {
        s.assign(raw.begin(), raw.end());
    } else {
        std::vector<uint32_t> w(raw.size() / 4);
        std::memcpy(w.data(), raw.data(), w.size() * 4);
        spirv_cross::CompilerGLSL c(std::move(w));
        spirv_cross::CompilerGLSL::Options o;
        o.version = 430, o.es = false, o.vulkan_semantics = false, o.enable_420pack_extension = true;
        o.emit_push_constant_as_uniform_buffer = true, o.separate_shader_objects = true;
        c.set_common_options(o);
        c.build_dummy_sampler_for_combined_images();
        c.build_combined_image_samplers();
        int unit = 0;
        for (auto& i : c.get_combined_image_samplers()) c.set_decoration(i.combined_id, spv::DecorationBinding, unit++);
        for (auto& r : c.get_shader_resources().push_constant_buffers) c.set_decoration(r.id, spv::DecorationBinding, 0);
        s = c.compile();
        // AdaptForUam's
        All(s, "#error No extensions available to emulate requested subgroup feature.",
            "#ifndef GOW3_SUBGROUP_FALLBACK\n#define GOW3_SUBGROUP_FALLBACK\n"
            "#define gl_SubgroupEqMask uvec4(1u, 0u, 0u, 0u)\n#define gl_SubgroupGeMask uvec4(1u, 0u, 0u, 0u)\n"
            "#define gl_SubgroupGtMask uvec4(0u)\n#define gl_SubgroupLeMask uvec4(1u, 0u, 0u, 0u)\n"
            "#define gl_SubgroupLtMask uvec4(0u)\n#define subgroupBallot(v) uvec4((v) ? 1u : 0u, 0u, 0u, 0u)\n#endif");
        if (s.find("GOW3_SUBGROUP_FALLBACK") != std::string::npos)
            All(s, "#elif defined(GL_ARB_shader_ballot)\n", "#elif defined(GL_ARB_shader_ballot) && !defined(GOW3_SUBGROUP_FALLBACK)\n");
        All(s, "uniform int SPIRV_Cross_BaseInstance;\n",
            "layout(binding = 1, std140) uniform Gow3Draw { vec4 gow3_tex_scale4[32]; int gow3_base_instance; };\n"
            "#define SPIRV_Cross_BaseInstance gow3_base_instance\n");
    }
    std::ofstream(std::string(argv[2]) + ".in") << s;
    std::ofstream(argv[2]) << gow3sw2::VulkanGlsl(s.c_str());
}
