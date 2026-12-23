#version 450
layout(location = 0) in ivec3 position;
layout(location = 1) in uint fraction;
layout(location = 2) in uint surface;
layout(location = 3) in uint uv;
layout(location = 4) in uint material;

struct Surface { uint bank, rgb, shadows, motion; };
layout(set = 0, binding = 0, std430) readonly buffer Surfaces { Surface face[]; } surfaces;
layout(set = 0, binding = 1, std430) readonly buffer Banks { uint tile[]; } banks;
layout(set = 1, binding = 0, std140) uniform View {
    vec2 scale;
    vec2 origin;
    vec4 row[3];
    ivec4 camera;
    uint serial;
    float previous_weight;
    float pal_phase;
} view;
layout(set = 1, binding = 1, std140) uniform Tile { vec2 scale, shift; } tile;

// Local patch: the ship glows that reach this face, found once per vertex instead of once per pixel.
struct Glow { vec4 center, across, along; uvec4 receivers, previous_receivers; };
layout(set = 1, binding = 2, std140) uniform RoadGlows { uint glow_count; Glow glows[15]; } road;
layout(location = 5) flat out uint glow_mask;
bool receives_glow(uint face, uvec4 ranges) {
    return any(lessThan(uvec4(face) - (ranges & 65535u), ranges >> 16));
}

layout(location = 0) out vec2 texcoord;
layout(location = 1) out vec3 rgb;
layout(location = 2) flat out uint state;
layout(location = 3) out vec3 shadow_position;
layout(location = 4) flat out uint shadow_receivers;

void main() {
    float delta_y = 0.0;
    uint color = surface, pulse = 0u;
    state = material;
    shadow_receivers = 0u;
    if ((material & (1u << 31)) != 0u) {
        Surface face = surfaces.face[uint(view.camera.w) + surface];
        uint tile = ((face.bank & 65535u) * 16u + (uv >> 2)) * 3u;
        uint corner = banks.tile[tile + 1u + ((uv >> 1) & 1u)] >> ((uv & 1u) * 16u);
        texcoord = vec2(corner & 255u, (corner >> 8) & 255u);
        state = banks.tile[tile];
        color = face.rgb;
        pulse = face.bank >> 16;
        shadow_receivers = face.shadows;
        if (face.motion == view.serial && view.previous_weight != 0.0)
            delta_y = float(bitfieldExtract(int(fraction), 12, 20)) * (view.previous_weight / 16.0);
    } else {
        texcoord = vec2(uv & 1023u, uv >> 10) * 0.25;
    }
    glow_mask = 0u;
    if (shadow_receivers >> 16 != 0u) {
        uint face = (shadow_receivers >> 16) - 1u;
        for (uint i = 0u; i < road.glow_count; ++i)
            if (receives_glow(face, road.glows[i].receivers) || receives_glow(face, road.glows[i].previous_receivers))
                glow_mask |= 1u << i;
    }
    rgb = vec3(uvec3(color, color >> 8, color >> 16) & 255u) * (1.0 / 255.0);
    if ((pulse & 32768u) != 0u && view.pal_phase != 0.0) {
        // Advance only the light. Pickup eligibility and cooldown stay on PAL.
        vec3 base = (pulse & 4096u) != 0u ? vec3(0, 163, 129) : vec3(251, 5, 163);
        float phase = float(pulse & 4095u) + 128.0 * view.pal_phase;
        rgb = mix(base, vec3(229, 200, 0), abs(sin(phase * (6.2831853 / 4096.0)))) / 255.0;
    }
    if ((pulse & 49152u) == 16384u && view.pal_phase != 0.0) {
        // Pit glow: ramp toward the level the next PAL update writes.
        vec3 next = float(pulse & 255u) * vec3(16, 96, 192) / (256.0 * 255.0);
        rgb = mix(rgb, next, view.pal_phase);
    }

    // Add the camera translation without overflow or losing close-range precision.
    ivec3 hi = (position >> 16) + (view.camera.xyz >> 16);
    ivec3 lo = (position & 65535) + (view.camera.xyz & 65535);
    hi += lo >> 16;
    lo &= 65535;
    ivec3 negative = ivec3(lessThan(hi, ivec3(0)));
    lo -= 65536 * negative;
    hi += negative;
    vec3 sub = vec3(uvec3(fraction, fraction >> 4, fraction >> 8) & 15u) / 16.0;
    sub.y += delta_y;
    precise vec3 p = (vec3(hi) * 65536.0 + (vec3(lo) + sub)) * 0.5;
    shadow_position = p * 2.0;
    precise vec3 camera_relative;
    for (int a = 0; a < 3; a++) {
        vec3 row = view.row[a].xyz;
        camera_relative[a] = (row.x * p.x + row.y * p.y + row.z * p.z) * (1.0 / 4096.0);
    }
    camera_relative.y *= view.row[1].w;
    camera_relative.z += view.row[2].w;
    vec4 clip = vec4(view.scale * camera_relative.xy + view.origin * camera_relative.z, 1.0, camera_relative.z);
    clip.xy = clip.xy * tile.scale + tile.shift * clip.w;
    gl_Position = clip;
}
