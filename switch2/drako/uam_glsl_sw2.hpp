// Switch 2: the GLSL the renderer writes for UAM (OpenGL dialect, Mesa 19) made acceptable to glslang's Vulkan rules,
// with the same meaning. uam2rt takes only SPIR-V. Plain C++, so the PC test (switch2/test) runs the same code.
#pragma once
#include <cctype>
#include <string>

namespace gow3sw2 {
inline bool IdentChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

// every whole-word `from`
inline int ReplaceWord(std::string& s, const std::string& from, const std::string& to) {
    int n = 0;
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at)) {
        const size_t end = at + from.size();
        if ((at && IdentChar(s[at - 1])) || (end < s.size() && IdentChar(s[end]))) {
            at = end;
            continue;
        }
        s.replace(at, from.size(), to);
        at += to.size();
        n++;
    }
    return n;
}

inline std::string VulkanGlsl(const char* glsl) {
    std::string s(glsl);
    // A ballot is the invocation's own bit (AdaptForUam's fallback, what the renderer was tuned with). glslang knows
    // these extensions, which UAM does not, and would take SPIRV-Cross's real ones: hidden from its #if chains.
    for (const char* ext : {"GL_KHR_shader_subgroup_ballot", "GL_NV_shader_thread_group", "GL_NV_shader_thread_shuffle",
                            "GL_ARB_shader_ballot"})
        ReplaceWord(s, ext, std::string("GOW3_NO_") + (ext + 3));
    // the fallback defines names starting with gl_, which glslang refuses
    for (const char* m : {"EqMask", "GeMask", "GtMask", "LeMask", "LtMask"})
        ReplaceWord(s, std::string("gl_Subgroup") + m, std::string("gow3_Subgroup") + m);
    // and SPIRV-Cross's stand-ins have the names of functions glslang has built in ("must have the same precision")
    for (const char* f : {"subgroupBallot", "subgroupInverseBallot", "subgroupBallotBitCount", "subgroupBallotBitExtract",
                          "subgroupBallotInclusiveBitCount", "subgroupBallotExclusiveBitCount", "subgroupBallotFindLSB",
                          "subgroupBallotFindMSB", "subgroupBroadcast", "subgroupBroadcastFirst"})
        ReplaceWord(s, f, std::string("gow3_") + f);
    // Vulkan's index includes the draw's first instance and OpenGL's does not; the renderer adds its own.
    ReplaceWord(s, "gl_VertexID", "gl_VertexIndex");
    const bool instance = ReplaceWord(s, "gl_InstanceID", "(gl_InstanceIndex - gl_BaseInstance)") > 0;
    // a point size is an output NAK refuses, and nothing draws points
    for (size_t at = s.find("gl_PointSize"); at != std::string::npos; at = s.find("gl_PointSize", at)) {
        const size_t semi = s.find(';', at);
        if (semi == std::string::npos) break;
        size_t line = s.rfind('\n', at);
        line = line == std::string::npos ? 0 : line + 1;
        const bool decl = s.compare(line, at - line, std::string(at - line, ' ')) != 0; // "float gl_PointSize;"
        const size_t eq = s.find('=', at);
        if (!decl && (eq == std::string::npos || eq > semi)) {
            at += 12;
            continue;
        }
        s.erase(decl ? line : at, semi + 1 - (decl ? line : at));
        at = decl ? line : at;
    }
    // gl_BaseInstance is GLSL 4.60's
    if (instance && s.compare(0, 9, "#version ") == 0) {
        const size_t eol = s.find('\n');
        s.replace(0, eol == std::string::npos ? s.size() : eol, "#version 460");
    }
    return s;
}
} // namespace gow3sw2
