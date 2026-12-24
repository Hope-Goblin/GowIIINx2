// Switch 2: switch/uam/gow3_uam.h on uam2's run-time compiler (ouncebrew/uam2, libuam2rt) in place of UAM. GLSL goes
// through glslang to SPIR-V (Vulkan rules, descriptor set 0; a binding number is the slot, counted per kind, as UAM
// counts them) and uam2rt makes a DKSH module for the console's GPU. After blur-nx's uam2rt_api.cpp (GPL-3.0,
// brendongl, RAM-1EL).
#include "../../switch/uam/gow3_uam.h"
#include "uam_glsl_sw2.hpp"

#include <uam2rt.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace {
std::mutex g_lock;
int g_state; // 0 not started, 1 ready, -1 failed

const EShLanguage Languages[] = {EShLangVertex,   EShLangTessControl, EShLangTessEvaluation,
                                 EShLangGeometry, EShLangFragment,    EShLangCompute};

void Note(char* log, size_t size, const char* what, const char* text) {
    if (log && size && !log[0]) std::snprintf(log, size, "%s%s", what, text ? text : "");
}

const TBuiltInResource& Limits() {
    static const TBuiltInResource limits = [] {
        TBuiltInResource r = *GetDefaultResources();
        r.maxClipDistances = 8, r.maxCullDistances = 8, r.maxCombinedClipAndCullDistances = 8;
        r.limits.nonInductiveForLoops = r.limits.whileLoops = r.limits.doWhileLoops = true;
        r.limits.generalUniformIndexing = r.limits.generalAttributeMatrixVectorIndexing = true;
        r.limits.generalVaryingIndexing = r.limits.generalSamplerIndexing = true;
        r.limits.generalVariableIndexing = r.limits.generalConstantMatrixVectorIndexing = true;
        return r;
    }();
    return limits;
}

bool ToSpirv(int stage, const char* glsl, std::vector<uint32_t>& words, char* log, size_t log_size) {
    const EShLanguage lang = Languages[stage];
    const std::string text = gow3sw2::VulkanGlsl(glsl);
    const char* p = text.c_str();
    glslang::TShader shader(lang);
    shader.setStrings(&p, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, lang, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);
    shader.setAutoMapLocations(true);
    const EShMessages rules = EShMessages(EShMsgSpvRules | EShMsgVulkanRules);
    if (!shader.parse(&Limits(), 430, false, rules)) {
        Note(log, log_size, "glslang: ", shader.getInfoLog());
        return false;
    }
    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(rules)) {
        Note(log, log_size, "glslang (link): ", program.getInfoLog());
        return false;
    }
    glslang::SpvOptions options;
    options.disableOptimizer = true;
    glslang::GlslangToSpv(*program.getIntermediate(lang), words, &options);
    if (words.empty()) Note(log, log_size, "glslang: ", "sem SPIR-V");
    return !words.empty();
}
} // namespace

extern "C" void* gow3_uam_compile(int stage, const char* glsl, size_t* size, char* log, size_t log_size) {
    if (size) *size = 0;
    if (log && log_size) log[0] = 0;
    if (stage < Gow3UamVertex || stage > Gow3UamCompute || !glsl) return nullptr;
    std::lock_guard<std::mutex> guard(g_lock);
    if (!g_state) g_state = glslang::InitializeProcess() && uam2rt_init() ? 1 : -1;
    if (g_state < 0) {
        Note(log, log_size, "uam2rt/glslang nao iniciou", nullptr);
        return nullptr;
    }
    std::vector<uint32_t> words;
    if (!ToSpirv(stage, glsl, words, log, log_size)) return nullptr;
    size_t bytes = 0;
    char* said = nullptr;
    void* module = uam2rt_compile_spirv(words.data(), words.size(), Uam2rtStage(stage), "main", nullptr, 0, &bytes, &said);
    if (said && !module) Note(log, log_size, "uam2: ", said);
    std::free(said);
    if (module && size) *size = bytes;
    return module;
}

/* UAM's debug switches (its GM107 scheduler, LDG loads): nothing to set in uam2 */
extern "C" void gow3_uam_set_safe_sched(int) {}
extern "C" void gow3_uam_set_ldg(int) {}
static_assert(Gow3UamVertex == int(Uam2rtStage_Vertex) && Gow3UamGeometry == int(Uam2rtStage_Geometry) &&
              Gow3UamFragment == int(Uam2rtStage_Fragment) && Gow3UamCompute == int(Uam2rtStage_Compute));
