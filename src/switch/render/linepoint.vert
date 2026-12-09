#version 460
// SDL's GPU renderer shaders (src/render/gpu/shaders/*.hlsl) in GLSL for
// UAM. sdl3-nx's deko3d backend binds each resource kind from slot 0.
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 0) out vec4 v_color;
layout(std140, binding = 0) uniform Context { mat4 mvp; };

void main()
{
    gl_Position = mvp * vec4(a_position, 0.0, 1.0);
    gl_PointSize = 1.0;
    v_color = a_color;
}
