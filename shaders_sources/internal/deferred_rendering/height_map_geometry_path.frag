#version 460 core

layout (location = 0) out vec3 gPosition;
layout (location = 1) out vec3 gNormal;
layout (location = 2) out vec4 gAlbedoSpec;

in VSOut {
    vec3 normal;
    vec3 frag_pos;
    vec2 tex_coords;
    mat3 tbn_mat;
} vs_out;


// textures
uniform vec4 u_base_color;
layout (binding = 14) uniform sampler2D texture_height;  

void main() {    

    gNormal = normalize(vs_out.tbn_mat * (texture(texture_height, vs_out.tex_coords).rgb * 2.0 - 1.0));
    gPosition = vs_out.frag_pos;
    
    gAlbedoSpec = u_base_color;
}