#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
layout(location = 3) in uint material;
#ifndef SKY_DRAW
layout(location = 4) in vec4 volume_point;
layout(location = 5) in uint contact;
#endif

layout(set = 1, binding = 0, std140) uniform View {
    vec2 scale;
    vec2 origin;
    float max_depth;
    float solid_pass; // local patch: 1 while drawing opaque faces
} view;
layout(set = 1, binding = 1, std140) uniform Tile { vec2 scale, shift; } tile;

layout(location = 0) out vec2 texcoord;
layout(location = 1) out vec3 rgb;
layout(location = 2) flat out uint state;
layout(location = 5) flat out uint atlas_bounds;
// DXC packs SV_Position after the varyings. The sky pixel shader must
// see it in the same register, so omit the world-only outputs for sky.
#ifndef SKY_DRAW
layout(location = 6) out vec4 volume;
layout(location = 9) flat out uint contact_range;
layout(location = 10) out vec3 contact_point;
// A flare's light centre on screen, the depth an occluder of it must
// exceed, and its light's radius in screen units; w is 0 for others.
layout(location = 12) flat out vec4 flare;
#endif

#ifndef SKY_DRAW
// Local patch: flare visibility is the same for the whole flare, so it is found here, not at every pixel.
layout(location = 7) flat out float flare_open;
layout(set = 0, binding = 0) uniform sampler2D scene_depth;
layout(set = 1, binding = 2, std140) uniform Emitters { vec4 tap[15 * 12]; } emitters;

// Quake 3 flares: the light's centre is depth tested, not the star's pixels.
// The share of its light ball (taps on a disc at half its radius, all on
// the centre pixel when that is smaller) that the opaque scene leaves open
// scales the whole star. The depth source covers the whole frame even when
// the color target is tiled. Never switch to the current fragment's depth.
float flare_visible() {
    ivec2 size = textureSize(scene_depth, 0);
    // Replay exhaust: resolve visibility of the emitting face, independent
    // of where on the halo this fragment lands. No world-space depth bias.
    int ship = int(round(uv.x)) - 1;
    if (ship >= 0 && ship < 15) {
        int first = ship * 12;
        float open = 0.0, total = 0.0;
        for (int i = 0; i < 12; ++i) {
            vec4 p = emitters.tap[first + i];
            total += p.w;
            if (p.w <= 0.0 || p.z < 0.0) continue;
            ivec2 at = min(ivec2(p.xy * vec2(size)), size - 1);
            if (texelFetch(scene_depth, at, 0).r <= p.z * 1.000001) open += p.w;
        }
        return total > 0.0 ? open / total : 0.0;
    }
    vec2 centre = (flare.xy * vec2(0.5, -0.5) + 0.5) * vec2(size);
    float spacing = flare.w * 0.5 * float(size.y);
    float open = 0.0, taps = 0.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            vec2 at = floor(centre + vec2(x, y) * (x * y != 0 ? 0.35355339 : 0.5) * spacing);
            if (any(lessThan(at, vec2(0.0))) || any(greaterThanEqual(at, vec2(size)))) continue;
            taps += 1.0;
            open += float(texelFetch(scene_depth, ivec2(at), 0).r <= flare.z);
        }
    if (taps > 0.0) return open / taps;
    ivec2 edge = ivec2(clamp(centre, vec2(0.0), vec2(size - 1)));
    return float(texelFetch(scene_depth, edge, 0).r <= flare.z);
}
#endif

void main() {
    texcoord = uv;
    rgb = color.rgb;
    state = material;
    atlas_bounds = packUnorm4x8(color);
#ifndef SKY_DRAW
    volume = volume_point;
    flare = vec4(0.0);
    flare_open = 1.0;
    if (volume_point.w < 0.0) {
        vec4 c = vec4(view.scale * volume_point.xy + view.origin * volume_point.z, 1.0, volume_point.z);
        // The light is a ball as deep as its occlusion tolerance. Compare
        // against copied depth in the world's viewport range, not clip depth.
        float radius = (volume_point.z + volume_point.w) / volume_point.z;
        flare = vec4(c.w > 0.0 ? c.xy / c.w : vec2(1e9), view.max_depth / -volume_point.w,
                     max(abs(view.scale.y) * radius, 1e-9));
        volume = vec4(0.0);
        flare_open = flare_visible();
    }
    contact_range = contact;
    contact_point = position;
#endif
    vec4 clip;
    if ((material & (1u << 27)) != 0u) {
        clip = vec4(position, 1.0);
    } else {
        // SDL GPU clip space has depth 0..1. Reverse Z and use an infinite far plane.
        clip = vec4(view.scale * position.xy + view.origin * position.z, 1.0, position.z);
    }
    clip.xy = clip.xy * tile.scale + tile.shift * clip.w;
#ifdef SKY_EARLY_Z
    // The late sky at cleared depth, reverse Z's far value: only untouched
    // pixels pass, and the depth test can run before shading. Drawn only
    // where every vertex is beyond depth 1, so no primitive is clipped.
    clip.z = 0.0;
#endif
#ifndef SKY_DRAW
    // Untextured translucent faces have no opaque pixels: skip them here instead of discarding each pixel.
    if (view.solid_pass != 0.0 && (material & (3u << 24)) == (2u << 24)) clip = vec4(0.0, 0.0, 0.0, 1.0);
#endif
    gl_Position = clip;
}
