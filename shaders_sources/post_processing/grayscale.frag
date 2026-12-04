#version 460 core

in vec2 v_tex_coords;

out vec4 FragColor;

layout (binding = 0) uniform sampler2D u_screen_texture;

void main() {
    vec4 color = texture(u_screen_texture, v_tex_coords);
    float average = 0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b;
    FragColor = vec4(average, average, average, 1.0);
}