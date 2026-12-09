#version 450
#ifdef WEBGPU
#extension GL_EXT_samplerless_texture_functions : require
layout(set = 2, binding = 0) uniform texture2D raster;
#else
layout(set = 2, binding = 0) uniform sampler2D raster;
#endif
layout(set = 3, binding = 0, std140) uniform Resolve { int factor, mode; ivec2 origin; } resolve;
layout(location = 0) out vec4 color;

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int n = resolve.factor;
    ivec2 start = (pixel - resolve.origin) * n;
    vec3 sum = vec3(0);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            sum += texelFetch(raster, start + ivec2(x, y), 0).rgb;
    vec3 rgb = sum / float(n * n);
    if (resolve.mode != 2) {
        const int matrix[16] = int[16](-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2);
        int offset = resolve.mode == 1 ? matrix[(pixel.y & 3) * 4 + (pixel.x & 3)] : 0;
        ivec3 code = clamp(ivec3(round(rgb * 255.0)) + offset, 0, 255) >> 3;
        rgb = vec3((code << 3) | (code >> 2)) / 255.0;
    }
    color = vec4(rgb, 1);
}
