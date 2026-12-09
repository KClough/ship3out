#version 460
// texture_advanced.frag.hlsl. HLSL's row-listed float3x3 constants become
// GLSL columns, so mul(m, v) is v * m here.
layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(std140, binding = 0) uniform Constants {
    float scRGB_output;
    float texture_type;
    float input_type;
    float color_scale;
    vec4 texel_size;

    float tonemap_method;
    float tonemap_factor1;
    float tonemap_factor2;
    float sdr_white_point;

    vec4 Yoffset;
    vec4 Rcoeff;
    vec4 Gcoeff;
    vec4 Bcoeff;
};

layout(binding = 0) uniform sampler2D texture0;
layout(binding = 1) uniform sampler2D texture1;
layout(binding = 2) uniform sampler2D texture2;

// These mirror the definitions in SDL_render_gpu.c.
const float TONEMAP_NONE = 0.0;
const float TONEMAP_LINEAR = 1.0;
const float TONEMAP_CHROME = 2.0;

const float TEXTURETYPE_NONE = 0.0;
const float TEXTURETYPE_RGB = 1.0;
const float TEXTURETYPE_RGB_PIXELART = 2.0;
const float TEXTURETYPE_RGBA = 3.0;
const float TEXTURETYPE_RGBA_PIXELART = 4.0;
const float TEXTURETYPE_PALETTE_NEAREST = 5.0;
const float TEXTURETYPE_PALETTE_LINEAR = 6.0;
const float TEXTURETYPE_PALETTE_PIXELART = 7.0;
const float TEXTURETYPE_NV12 = 8.0;
const float TEXTURETYPE_NV21 = 9.0;
const float TEXTURETYPE_YUV = 10.0;

const float INPUTTYPE_UNSPECIFIED = 0.0;
const float INPUTTYPE_SRGB = 1.0;
const float INPUTTYPE_SCRGB = 2.0;
const float INPUTTYPE_HDR10 = 3.0;

const mat3 mat709to2020 = mat3(
    vec3(0.627404, 0.329283, 0.043313),
    vec3(0.069097, 0.919541, 0.011362),
    vec3(0.016391, 0.088013, 0.895595));

const mat3 mat2020to709 = mat3(
    vec3(1.660496, -0.587656, -0.072840),
    vec3(-0.124547, 1.132895, -0.008348),
    vec3(-0.018154, -0.100597, 1.118751));

float sRGBtoLinear(float v)
{
    return v <= 0.04045 ? v / 12.92 : pow(abs(v + 0.055) / 1.055, 2.4);
}

float sRGBfromLinear(float v)
{
    return v <= 0.0031308 ? v * 12.92 : pow(abs(v), 1.0 / 2.4) * 1.055 - 0.055;
}

vec3 PQtoLinear(vec3 v)
{
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;
    const float oo_m1 = 1.0 / 0.1593017578125;
    const float oo_m2 = 1.0 / 78.84375;

    vec3 num = max(pow(abs(v), vec3(oo_m2)) - c1, 0.0);
    vec3 den = c2 - c3 * pow(abs(v), vec3(oo_m2));
    return 10000.0 * pow(abs(num / den), vec3(oo_m1)) / sdr_white_point;
}

vec3 ApplyTonemap(vec3 v)
{
    if (tonemap_method == TONEMAP_LINEAR) {
        v *= tonemap_factor1;
    } else if (tonemap_method == TONEMAP_CHROME) {
        if (input_type == INPUTTYPE_SCRGB) {
            // Convert to BT.2020 colorspace for tone mapping
            v = v * mat709to2020;
        }

        float vmax = max(v.r, max(v.g, v.b));
        if (vmax > 0.0) {
            float scale = (1.0 + tonemap_factor1 * vmax) / (1.0 + tonemap_factor2 * vmax);
            v *= scale;
        }

        if (input_type == INPUTTYPE_SCRGB) {
            // Convert to BT.709 colorspace after tone mapping
            v = v * mat2020to709;
        }
    }
    return v;
}

vec4 SamplePaletteNearest(vec2 uv)
{
    float index = texture(texture0, uv).r * 255.0;
    return texture(texture1, vec2((index + 0.5) / 256.0, 0.5));
}

// Implementation with thanks from bgolus:
// https://discussions.unity.com/t/how-to-make-data-shader-support-bilinear-trilinear/598639/8
vec4 SamplePaletteLinear(vec2 uv)
{
    // scale & offset uvs to integer values at texel centers
    vec2 uv_texels = uv * texel_size.zw + 0.5;

    // get uvs for the center of the 4 surrounding texels by flooring
    vec4 uv_min_max = vec4((floor(uv_texels) - 0.5) * texel_size.xy, (floor(uv_texels) + 0.5) * texel_size.xy);

    // blend factor
    vec2 uv_frac = fract(uv_texels);

    // sample all 4 texels
    vec4 texelA = SamplePaletteNearest(uv_min_max.xy);
    vec4 texelB = SamplePaletteNearest(uv_min_max.xw);
    vec4 texelC = SamplePaletteNearest(uv_min_max.zy);
    vec4 texelD = SamplePaletteNearest(uv_min_max.zw);

    // bilinear interpolation
    return mix(mix(texelA, texelB, uv_frac.y), mix(texelC, texelD, uv_frac.y), uv_frac.x);
}

vec2 GetPixelArtUV(vec2 uv)
{
    // box filter size in texel units
    vec2 boxSize = clamp(fwidth(uv) * texel_size.zw, 1e-5, 1.0);

    // scale uv by texture size to get texel coordinate
    vec2 tx = uv * texel_size.zw - 0.5 * boxSize;

    // compute offset for pixel-sized box filter
    vec2 txOffset = smoothstep(1.0 - boxSize, vec2(1.0), fract(tx));

    // compute bilinear sample uv coordinates
    return (floor(tx) + 0.5 + txOffset) * texel_size.xy;
}

vec3 YUVtoRGB(vec3 yuv)
{
    yuv += Yoffset.xyz;
    return vec3(dot(yuv, Rcoeff.xyz), dot(yuv, Gcoeff.xyz), dot(yuv, Bcoeff.xyz));
}

vec4 GetInputColor()
{
    vec4 rgba;

    if (texture_type == TEXTURETYPE_NONE) {
        rgba = vec4(1.0);
    } else if (texture_type == TEXTURETYPE_RGBA) {
        rgba = texture(texture0, v_uv);
    } else if (texture_type == TEXTURETYPE_RGBA_PIXELART) {
        vec2 uv = GetPixelArtUV(v_uv);
        rgba = textureGrad(texture0, uv, dFdx(v_uv), dFdy(v_uv));
    } else if (texture_type == TEXTURETYPE_RGB) {
        rgba = vec4(texture(texture0, v_uv).rgb, 1.0);
    } else if (texture_type == TEXTURETYPE_RGB_PIXELART) {
        vec2 uv = GetPixelArtUV(v_uv);
        rgba = vec4(textureGrad(texture0, uv, dFdx(v_uv), dFdy(v_uv)).rgb, 1.0);
    } else if (texture_type == TEXTURETYPE_PALETTE_NEAREST) {
        rgba = SamplePaletteNearest(v_uv);
    } else if (texture_type == TEXTURETYPE_PALETTE_LINEAR) {
        rgba = SamplePaletteLinear(v_uv);
    } else if (texture_type == TEXTURETYPE_PALETTE_PIXELART) {
        rgba = SamplePaletteLinear(GetPixelArtUV(v_uv));
    } else if (texture_type == TEXTURETYPE_NV12) {
        rgba = vec4(YUVtoRGB(vec3(texture(texture0, v_uv).r, texture(texture1, v_uv).rg)), 1.0);
    } else if (texture_type == TEXTURETYPE_NV21) {
        rgba = vec4(YUVtoRGB(vec3(texture(texture0, v_uv).r, texture(texture1, v_uv).gr)), 1.0);
    } else if (texture_type == TEXTURETYPE_YUV) {
        rgba = vec4(YUVtoRGB(vec3(texture(texture0, v_uv).r, texture(texture1, v_uv).r,
                                  texture(texture2, v_uv).r)), 1.0);
    } else {
        // Error!
        rgba = vec4(1.0, 0.0, 1.0, 1.0);
    }
    return rgba;
}

vec3 GetOutputColorFromSRGB(vec3 rgb)
{
    if (scRGB_output != 0.0) {
        rgb = vec3(sRGBtoLinear(rgb.r), sRGBtoLinear(rgb.g), sRGBtoLinear(rgb.b));
    }
    return rgb * color_scale;
}

vec3 GetOutputColorFromLinear(vec3 rgb)
{
    vec3 result = rgb * color_scale;
    if (scRGB_output == 0.0) {
        result = clamp(vec3(sRGBfromLinear(result.r), sRGBfromLinear(result.g), sRGBfromLinear(result.b)), 0.0, 1.0);
    }
    return result;
}

void main()
{
    vec4 rgba = GetInputColor();
    vec4 result;

    if (input_type == INPUTTYPE_HDR10) {
        rgba.rgb = PQtoLinear(rgba.rgb);
    }

    if (tonemap_method != TONEMAP_NONE) {
        rgba.rgb = ApplyTonemap(rgba.rgb);
    }

    if (input_type == INPUTTYPE_SRGB) {
        result = vec4(GetOutputColorFromSRGB(rgba.rgb), rgba.a);
    } else if (input_type == INPUTTYPE_SCRGB) {
        result = vec4(GetOutputColorFromLinear(rgba.rgb), rgba.a);
    } else if (input_type == INPUTTYPE_HDR10) {
        result = vec4(GetOutputColorFromLinear(rgba.rgb * mat2020to709), rgba.a);
    } else {
        result = vec4(rgba.rgb * color_scale, rgba.a);
    }

    o_color = result * v_color;
}
