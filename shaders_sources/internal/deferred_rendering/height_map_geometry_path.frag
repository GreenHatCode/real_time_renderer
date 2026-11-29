#version 460 core


in VSOut {
    vec3 normal;
    vec3 frag_pos;
    vec2 tex_coords;
    mat3 tbn_mat;
} vs_out;

struct Material {
    vec4 base_color;
    vec3 emissive_color;
    float metallic_factor;
    float roughness_factor;
    float ao_strength;
    float alpha_cutoff;
    int alpha_mask;    
    int is_transparent;
    float transmission_factor;
};

layout (location = 0) out vec4 gPosition;
layout (location = 1) out vec4 gNormal;
layout (location = 2) out vec4 gAlbedoSpec;
layout (location = 3) out vec4 gORM; // R = AO, G = Roughness, B = Metallic
layout (location = 4) out vec4 gEmissive;

uniform Material material;

// textures
layout (binding = 8) uniform sampler2D texture_albedo;
layout (binding = 9) uniform sampler2D texture_normal;
layout (binding = 10) uniform sampler2D texture_metallic;
layout (binding = 11) uniform sampler2D texture_roughness;
layout (binding = 12) uniform sampler2D texture_ao;
layout (binding = 13) uniform sampler2D texture_emissive;
layout (binding = 14) uniform sampler2D texture_height;

void main() {    
    vec4 albedo = texture(texture_albedo, vs_out.tex_coords) * material.base_color;
    if (material.alpha_mask == 1 && albedo.a < material.alpha_cutoff) {
        discard; 
    }

    vec3 tangent_normal = texture(texture_normal, vs_out.tex_coords).rgb * 2.0 - 1.0;
    vec3 world_normal = normalize(vs_out.tbn_mat * (texture(texture_height, vs_out.tex_coords).rgb * 2.0 - 1.0));

    float metallic = texture(texture_metallic, vs_out.tex_coords).b * material.metallic_factor;
    float roughness = texture(texture_roughness, vs_out.tex_coords).g * material.roughness_factor;
    
    float raw_ao = texture(texture_ao, vs_out.tex_coords).r;
    float ao = mix(1.0, raw_ao, material.ao_strength);

    vec3 emissive = material.emissive_color * texture(texture_emissive, vs_out.tex_coords).rgb;

    gPosition = vec4(vs_out.frag_pos, 1.0);
    gNormal = vec4(world_normal, 1.0);
    gAlbedoSpec = albedo;
    gORM = vec4(ao, clamp(roughness, 0.04, 1.0), metallic, 1.0);
    gEmissive = vec4(emissive, 1.0);

}