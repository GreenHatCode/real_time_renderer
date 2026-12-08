#version 460 core

in vec2 v_tex_coords;

out vec4 FragColor;

layout (binding = 0) uniform sampler2D u_screen_texture;
uniform float u_gamma;

vec3 pbr_neutral_tone_mapping(vec3 color) {
    const float START_COMPRESSION = 0.8 - 0.04;
    const float DESATURATION = 0.15;

    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;

    float peak = max(color.r, max(color.g, color.b));
    if (peak < START_COMPRESSION) return color;

    const float d = 1.0 - START_COMPRESSION;
    float new_peak = 1.0 - d * d / (peak + d - START_COMPRESSION);
    color *= new_peak / peak;

    float g = 1.0 - 1.0 / (DESATURATION * (peak - new_peak) + 1.0);
    return mix(color, vec3(new_peak), g);
}

void main() {
    vec3 color = pbr_neutral_tone_mapping(texture(u_screen_texture, v_tex_coords).rgb);
    color = pow(max(color, vec3(0.0)), vec3(1.0/u_gamma));
    FragColor = vec4(color, 1.0);
} 