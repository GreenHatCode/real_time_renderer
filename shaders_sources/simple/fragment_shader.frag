#version 460 core

in VSOut {
    vec3 normal;
    vec3 frag_pos;
    vec2 tex_coords;
    mat3 tbn_mat;
} vs_out;

out vec4 FragColor;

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

struct GPUDirectionalLight {
    vec4 direction; // xyz = direction
    vec4 ambient;   // xyz = ambient
    vec4 diffuse;   // xyz = diffuse
    vec4 specular;  // xyz = specular
    vec4 color;     // xyz = color
    mat4 light_space_matrix; // light's projection_mat * view_mat
};

struct GPUPointLight {
    vec4 position;  // xyz = position, w = constant
    vec4 ambient;   // xyz = ambient,  w = linear
    vec4 diffuse;   // xyz = diffuse,  w = quadratic
    vec4 specular;  // xyz = specular, w = far_plane
    vec4 color;     // xyz = color
    mat4 light_space_matrix; // light's projection_mat * view_mat
};

struct GPUSpotLight {
    vec4 position;  // xyz = position,  w = cut_off
    vec4 direction; // xyz = direction, w = outer_cut_off
    vec4 ambient;   // xyz = ambient,   w = constant
    vec4 diffuse;   // xyz = diffuse,   w = linear
    vec4 specular;  // xyz = specular,  w = quadratic
    vec4 color;     // xyz = color
    mat4 light_space_matrix; // light's projection_mat * view_mat
};

struct PBRReturn {
    vec3 radiance;
    vec3 total_diffuse;
    vec3 total_specular;
};

struct PBRParams {
    vec3 f0;
    vec3 albedo;
    float metallic;
    float roughness;
    float ao;
    vec3 emissive;
};

const int MAX_LIGHTS_PER_TYPE = 10;
const float DEFAULT_AMBIENT = 0.1;
const float PI = 3.14159265359;
const vec3 DIA_ELECTRIC_F0 = vec3(0.04);
const float MIN_ROUGHNESS = 0.04;
const float MAX_ROUGHNESS = 1.0;
const vec3 ENV_REFLECTION_PRESCALER = vec3(0.25);

layout(std140, binding = 0) uniform FrameData {
    mat4 view_mat;
    mat4 projection_mat;
    vec4 camera_pos; // xyz = camera_position_, w = unused
};

layout(std140, binding = 1) uniform LightsData {
    GPUDirectionalLight dir_lights[MAX_LIGHTS_PER_TYPE];
    GPUPointLight       point_lights[MAX_LIGHTS_PER_TYPE];
    GPUSpotLight        spot_lights[MAX_LIGHTS_PER_TYPE];
    ivec4               light_counts; // x = dir, y = point, z = spot, w = unused
};

uniform Material material;

// textures
layout (binding = 8) uniform sampler2D texture_albedo;
layout (binding = 9) uniform sampler2D texture_normal;
layout (binding = 10) uniform sampler2D texture_metallic;
layout (binding = 11) uniform sampler2D texture_roughness;
layout (binding = 12) uniform sampler2D texture_ao;
layout (binding = 13) uniform sampler2D texture_emissive;

///////////////////////////////////////////////////////////////////
//                          PBR functions

float distribution_ggx(vec3 normal, vec3 halfway_dir, float roughness) {
    float a = roughness * roughness;
    float a2 = a*a;
    float normal_dot_halfway = max(dot(normal, halfway_dir), 0.0);
    float normal_dot_halfway2 = pow(normal_dot_halfway, 2);

    float nom   = a2;
    float denom = (normal_dot_halfway2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return nom / denom;
}

float geometry_schlick_ggx(float normal_dot_view, float roughness) {
    float r = (roughness + 1.0);
    float k = (r*r) / 8.0;

    float nom = normal_dot_view;
    float denom = normal_dot_view * (1.0 - k) + k;

    return nom / denom;
}

float geometry_smith(vec3 normal, vec3 view_dir, vec3 light_dir, float roughness) {
    float normal_dot_view = max(dot(normal, view_dir), 0.0);
    float normal_dot_light = max(dot(normal, light_dir), 0.0);
    float ggx2 = geometry_schlick_ggx(normal_dot_view, roughness);
    float ggx1 = geometry_schlick_ggx(normal_dot_light, roughness);

    return ggx1 * ggx2;
}

vec3 fresnel_schlick(float cos_theta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

vec3 crook_torrance_brdf(PBRParams params, vec3 normal, vec3 half_way, vec3 view_dir, vec3 light_dir) {
    float NDF = distribution_ggx(normal, half_way, params.roughness);   
    float G = geometry_smith(normal, view_dir, light_dir, params.roughness);      
    vec3 F = fresnel_schlick(max(dot(half_way, view_dir), 0.0), params.f0);
        
    vec3 numerator = NDF * G * F; 
    float denominator = 4.0 * max(dot(normal, view_dir), 0.0) * max(dot(normal, light_dir), 0.0) + 0.0001; // + 0.0001 to prevent division by zero
    vec3 specular = numerator / denominator;

    return specular;
}

PBRReturn pbr_dir_lights_radiance(PBRParams params, vec3 view_dir, vec3 normal) {

    PBRReturn result;
    result.radiance = vec3(0.0);
    result.total_diffuse = vec3(0.0);
    result.total_specular = vec3(0.0);

    for (uint i = 0; i < light_counts.x; ++i) {

        // retrive light's parameters from packed UBO's data
        vec3 l_direction = dir_lights[i].direction.xyz;
        vec3 l_color = dir_lights[i].color.xyz;


        // calculate per-light parameters
        vec3 light_dir = -l_direction;
        vec3 half_way = normalize(view_dir + light_dir);
        vec3 radiance = l_color;

        vec3 specular = crook_torrance_brdf(params, normal, half_way, view_dir, light_dir);
        
        // kS is equal to Fresnel
        // according to energy conservation kS + kD = 1.0
        vec3 kD = vec3(1.0) - fresnel_schlick(max(dot(half_way, view_dir), 0.0), params.f0);
        // multiply kD by the inverse metalness such that only non-metals 
        // have diffuse lighting, or a linear blend if partly metal (pure metals have no diffuse light)
        kD *= 1.0 - params.metallic;	  
        vec3 diffuse = kD * params.albedo / PI;

        // general light's impact prescaler     
        // (light's impact always depends on angle between light ray and surface)
        float normal_dot_light = max(dot(normal, light_dir), 0.0);        
        result.radiance += (diffuse + specular) * radiance * normal_dot_light;  // note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again
    
        // glass render
        result.total_diffuse  += diffuse * radiance * normal_dot_light;
        result.total_specular += specular * radiance * normal_dot_light;
    }

    return result;
}

PBRReturn pbr_point_lights_radiance(PBRParams params, vec3 view_dir, vec3 normal, vec3 frag_pos) {

    PBRReturn result;
    result.radiance = vec3(0.0);
    result.total_diffuse = vec3(0.0);
    result.total_specular = vec3(0.0);

    for (uint i = 0; i < light_counts.y; ++i) {

        // retrive light's parameters from packed UBO's data
        vec3 l_position = point_lights[i].position.xyz;
        float l_far_plane = point_lights[i].specular.w;
        float l_constant = point_lights[i].position.w;
        float l_linear = point_lights[i].ambient.w;
        float l_quadratic = point_lights[i].diffuse.w;
        vec3 l_diffuse = point_lights[i].diffuse.xyz;
        vec3 l_specular = point_lights[i].specular.xyz;
        vec3 l_color = point_lights[i].color.xyz;


        // calculate per-light radiance
        vec3 light_dir = normalize(l_position - frag_pos);
        vec3 half_way = normalize(view_dir + light_dir);

        float distance = length(l_position - frag_pos);
        float attenuation = 1.0 / (l_constant  + l_linear * distance + l_quadratic * pow(distance, 2));
        vec3 radiance = l_color * attenuation;

        vec3 specular = crook_torrance_brdf(params, normal, half_way, view_dir, light_dir);
        
        // kS is equal to Fresnel
        // according to energy conservation kS + kD = 1.0
        vec3 kD = vec3(1.0) - fresnel_schlick(max(dot(half_way, view_dir), 0.0), params.f0);
        // multiply kD by the inverse metalness such that only non-metals 
        // have diffuse lighting, or a linear blend if partly metal (pure metals have no diffuse light)
        kD *= 1.0 - params.metallic;	
        vec3 diffuse = kD * params.albedo / PI;  

        // general light's impact prescaler 
        // (light's impact always depends on angle between light ray and surface)
        float normal_dot_light = max(dot(normal, light_dir), 0.0);        
        result.radiance += (diffuse + specular) * radiance * normal_dot_light;  // note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again
    
        // glass render
        result.total_diffuse  += diffuse * radiance * normal_dot_light;
        result.total_specular += specular * radiance * normal_dot_light;
    }

    return result;
}

PBRReturn pbr_spot_lights_radiance(PBRParams params, vec3 view_dir, vec3 normal, vec3 frag_pos) {

    PBRReturn result;
    result.radiance = vec3(0.0);
    result.total_diffuse = vec3(0.0);
    result.total_specular = vec3(0.0);

    for (uint i = 0; i < light_counts.z; ++i) {

        // retrive light's parameters from packed UBO's data
        vec3 l_position = spot_lights[i].position.xyz;
        vec3 l_direction = spot_lights[i].direction.xyz;
        float l_cut_off = spot_lights[i].position.w;
        float l_outer_cut_off = spot_lights[i].direction.w;
        float l_constant = spot_lights[i].ambient.w;
        float l_linear = spot_lights[i].diffuse.w;
        float l_quadratic = spot_lights[i].specular.w;
        vec3 l_color = spot_lights[i].color.xyz;


        // calculate per-light radiance
        vec3 light_dir = normalize(l_position - frag_pos);; // normalized on cpu side
        vec3 half_way = normalize(view_dir + light_dir);

        float distance = length(l_position - frag_pos);
        float attenuation = 1.0 / (l_constant  + l_linear * distance + l_quadratic * pow(distance, 2));
        vec3 radiance = l_color * attenuation;

        float theta = dot(light_dir, -l_direction);
        float epsilon = l_cut_off - l_outer_cut_off;
        float intensity = clamp((theta - l_outer_cut_off) / epsilon, 0.0, 1.0);

        vec3 specular = crook_torrance_brdf(params, normal, half_way, view_dir, light_dir);
        
        // kS is equal to Fresnel
        // according to energy conservation kS + kD = 1.0
        vec3 kD = vec3(1.0) - fresnel_schlick(max(dot(half_way, view_dir), 0.0), params.f0);;
        // multiply kD by the inverse metalness such that only non-metals 
        // have diffuse lighting, or a linear blend if partly metal (pure metals have no diffuse light)
        kD *= 1.0 - params.metallic;	  
        vec3 diffuse = (kD * params.albedo / PI) * intensity;

        // general light's impact prescaler 
        // (light's impact always depends on angle between light ray and surface)
        float normal_dot_light = max(dot(normal, light_dir), 0.0);        
        result.radiance += (diffuse + specular) * radiance * normal_dot_light;  // note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again
    
        // glass render
        result.total_diffuse  += diffuse * radiance * normal_dot_light;
        result.total_specular += specular * radiance * normal_dot_light;
    }

    return result;
}



///////////////////////////////////////////////////////////////////

void main() {

    // basic fragment properties
    vec4 albedo_base = texture(texture_albedo, vs_out.tex_coords) * material.base_color;
    vec3 tangent_normal = texture(texture_normal, vs_out.tex_coords).rgb * 2.0 - 1.0;
    vec3 unit_normal = normalize(vs_out.tbn_mat * tangent_normal);
    vec3 view_dir = normalize(camera_pos.xyz - vs_out.frag_pos);

    if (material.alpha_mask == 1 && albedo_base.a < material.alpha_cutoff) discard;


    // PBR material properties
    PBRParams params;
    params.albedo = vec3(albedo_base);
    params.metallic = texture(texture_metallic, vs_out.tex_coords).b * material.metallic_factor;
    params.roughness = clamp(texture(texture_roughness, vs_out.tex_coords).g * material.roughness_factor, MIN_ROUGHNESS, MAX_ROUGHNESS); // clamping prevents distribution_ggx producing 0
    
    float raw_ao = texture(texture_ao, vs_out.tex_coords).r;
    params.ao = mix(1.0, raw_ao, material.ao_strength);
    params.emissive = material.emissive_color * texture(texture_emissive, vs_out.tex_coords).rgb;


    // calculate reflectance at normal incidence; if dia-electric (like plastic) use F0 
    // of 0.04 and if it's a metal, use the albedo color as F0 (metallic workflow) 
    params.f0 = mix(DIA_ELECTRIC_F0, params.albedo, params.metallic);

    // compute each light impact
    PBRReturn dir_lights_impact = pbr_dir_lights_radiance(params, view_dir, unit_normal);
    PBRReturn point_lights_impact = pbr_point_lights_radiance(params, view_dir, unit_normal, vs_out.frag_pos);
    PBRReturn spot_lights_impact = pbr_spot_lights_radiance(params, view_dir, unit_normal, vs_out.frag_pos);

    PBRReturn result_impact;
    result_impact.radiance = dir_lights_impact.radiance + point_lights_impact.radiance + spot_lights_impact.radiance;
    result_impact.total_diffuse = dir_lights_impact.total_diffuse + point_lights_impact.total_diffuse + spot_lights_impact.total_diffuse;
    result_impact.total_specular = dir_lights_impact.total_specular + point_lights_impact.total_specular + spot_lights_impact.total_specular;

    // ambient lighting (note that the next IBL tutorial will replace 
    // this ambient lighting with environment lighting).
    vec3 ambient = DEFAULT_AMBIENT * params.albedo * params.ao;
    vec3 color = ambient + result_impact.radiance;

    // glass rendering
    float surface_alpha = albedo_base.a * (1.0 - material.transmission_factor);
    vec3 F = fresnel_schlick(max(dot(unit_normal, view_dir), 0.0), params.f0);

    // Subtle ambient environment reflection so grazing edges catch light instead of turning black
    vec3 env_reflection = ENV_REFLECTION_PRESCALER * F; // TODO: rewrite or on cubemap or more realistic system
    float fresnel_alpha = max(F.r, max(F.g, F.b)) * 0.25 * material.transmission_factor; // keeping glass mostly transparent even at grazing angles

    float final_alpha = clamp(surface_alpha + fresnel_alpha + length(result_impact.total_specular), 0.0, 1.0);
    color = (result_impact.total_diffuse + ambient) * surface_alpha + result_impact.total_specular + env_reflection + params.emissive;



    // HDR tonemapping
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0/2.2)); // TODO: maybe remove, but scene looks a lot more dark without it
    FragColor = vec4(color, final_alpha);

}

