#ifndef WIPE_R_SHADER_H
#define WIPE_R_SHADER_H

#include <SDL3/SDL_gpu.h>

/* Every R shader header holds SPIR-V (WGSL on the web, deko3d's DKSH on the
 * Switch) as <name>, and the build's SDL_shadercross translations as
 * <name>_msl and <name>_dxil. */
#ifdef __EMSCRIPTEN__
#define R_SHADER_BASE SDL_GPU_SHADERFORMAT_WGSL
#elif defined(__SWITCH__)
#define R_SHADER_BASE SDL_GPU_SHADERFORMAT_PRIVATE
#else
#define R_SHADER_BASE SDL_GPU_SHADERFORMAT_SPIRV
#endif
/* SPIRV-Cross renames MSL's entry point, which may not be called main. */
#ifdef R_SHADER_MSL
#define R_SHADER_MSL_FORMAT SDL_GPU_SHADERFORMAT_MSL
#define R_SHADER_MSL_CODE(name) { SDL_GPU_SHADERFORMAT_MSL, name##_msl, sizeof name##_msl, "main0" },
#else
#define R_SHADER_MSL_FORMAT 0
#define R_SHADER_MSL_CODE(name)
#endif
#ifdef R_SHADER_DXIL
#define R_SHADER_DXIL_FORMAT SDL_GPU_SHADERFORMAT_DXIL
#define R_SHADER_DXIL_CODE(name) { SDL_GPU_SHADERFORMAT_DXIL, name##_dxil, sizeof name##_dxil, "main" },
#else
#define R_SHADER_DXIL_FORMAT 0
#define R_SHADER_DXIL_CODE(name)
#endif
#define R_SHADER_FORMATS (R_SHADER_BASE | R_SHADER_MSL_FORMAT | R_SHADER_DXIL_FORMAT)
#define R_SHADER_VARIANTS (1 + (R_SHADER_MSL_FORMAT != 0) + (R_SHADER_DXIL_FORMAT != 0))

typedef struct {
    SDL_GPUShaderFormat format;
    const Uint8 *code;
    size_t size;
    const char *entrypoint;
} RShaderCode;

/* One shader's variants, as a temporary array. */
#define R_SHADER_CODE(name) ((const RShaderCode[]){ \
    { R_SHADER_BASE, name, sizeof name, "main" }, R_SHADER_MSL_CODE(name) R_SHADER_DXIL_CODE(name) })

/* The variant the device takes. The device was created for R_SHADER_FORMATS,
 * so one always matches. */
static inline const RShaderCode *r_shader_code(SDL_GPUDevice *device, const RShaderCode *variants)
{
    const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    for (int i = 0; i < R_SHADER_VARIANTS; i++)
        if (formats & variants[i].format) return &variants[i];
    return &variants[0];
}

/* SDL_CreateGPUShader with the code, format and entry point the device takes. */
static inline SDL_GPUShader *r_shader_create(SDL_GPUDevice *device, const RShaderCode *variants,
                                             SDL_GPUShaderCreateInfo info)
{
    const RShaderCode *code = r_shader_code(device, variants);
    info.code = code->code;
    info.code_size = code->size;
    info.entrypoint = code->entrypoint;
    info.format = code->format;
    return SDL_CreateGPUShader(device, &info);
}

#endif
