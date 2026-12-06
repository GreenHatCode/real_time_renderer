#version 460 core

in vec2 v_tex_coords;

out vec4 FragColor;

layout (binding = 0) uniform sampler2D u_screen_texture;
uniform float u_gamma;

void main() {
    vec3 color = pow(max(texture(u_screen_texture, v_tex_coords).rgb, vec3(0.0)), vec3(1.0/u_gamma));
    FragColor = vec4(color, 1.0);
} 