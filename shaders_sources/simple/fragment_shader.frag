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

const int MAX_LIGHTS_PER_TYPE = 10;
const float DEFAULT_AMBIENT = 0.1;
const float PI = 3.14159265359;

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
// shadow mapping
layout (binding = 0) uniform sampler2DArray u_directional_lights_shadow_map_array;
layout (binding = 1) uniform sampler2DArray u_spot_lights_shadow_map_array; 
layout (binding = 2) uniform samplerCubeArray u_point_lights_shadow_map_array; 

// textures
layout (binding = 8) uniform sampler2D texture_albedo;
layout (binding = 9) uniform sampler2D texture_normal;
layout (binding = 10) uniform sampler2D texture_metallic;
layout (binding = 11) uniform sampler2D texture_roughness;
layout (binding = 12) uniform sampler2D texture_ao;
layout (binding = 13) uniform sampler2D texture_emissive;

float calculate_shadow(
    sampler2DArray depth_map, 
    vec4 frag_pos_light_space, 
    uint layer, 
    vec3 light_dir, 
    vec3 frag_normal
)
{
    vec3 ndc_coords = frag_pos_light_space.xyz / frag_pos_light_space.w;
    ndc_coords = ndc_coords * 0.5 + 0.5;
    
    if (ndc_coords.z > 1.0 || ndc_coords.x < 0.0 || ndc_coords.x > 1.0 || ndc_coords.y < 0.0 || ndc_coords.y > 1.0) {
        return 0.0;
    }

    float closest_depth = texture(depth_map, vec3(ndc_coords.xy, layer)).r;
    float curr_depth = ndc_coords.z;

    float bias = max(0.005 * (1.0 - dot(frag_normal, light_dir)), 0.0005);
    bias *= max((1.0 - curr_depth) * 5.0, 0.001);
    
    return curr_depth - bias > closest_depth ? 1.0 : 0.0;
}

float calculate_point_light_shadow(
    samplerCubeArray depth_map, 
    vec3 frag_pos, 
    uint layer, 
    vec3 light_pos, 
    float far_plane,
    vec3 frag_normal
)
{
    vec3 frag_to_light = frag_pos - light_pos;
    float closest_depth = texture(depth_map, vec4(frag_to_light, layer)).r;
    closest_depth *= far_plane;

    float curr_depth = length(frag_to_light);

    float bias = max(0.051 * (1.0 - dot(frag_normal, normalize(frag_to_light))), 0.005);
    return curr_depth - bias > closest_depth ? 1.0 : 0.0;
}



vec3 process_directional_lights(vec3 unit_normal, vec3 view_dir, vec3 frag_pos, vec3 diffuse_color) {
    vec3 diffuse = vec3(0.0);

    for (uint i = 0; i < light_counts.x; ++i) {
        vec3 l_direction = dir_lights[i].direction.xyz;
        vec3 l_color = dir_lights[i].color.xyz;

        vec4 frag_pos_light_space = dir_lights[i].light_space_matrix * vec4(frag_pos, 1.0);
        float shadow = calculate_shadow(
            u_directional_lights_shadow_map_array, frag_pos_light_space, i, l_direction, unit_normal
        );

        float diff = max(dot(unit_normal, -l_direction), 0.0);
        diffuse += diff * l_color * (1.0 - shadow) * diffuse_color;
    }
    
    return diffuse;
}

vec3 process_point_lights(vec3 unit_normal, vec3 view_dir, vec3 frag_pos, vec3 diffuse_color) {
    vec3 diffuse = vec3(0.0);
    vec3 specular = vec3(0.0);

    for (uint i = 0; i < light_counts.y; ++i) {

        vec3 l_position = point_lights[i].position.xyz;
        float l_far_plane = point_lights[i].specular.w;
        float l_constant = point_lights[i].position.w;
        float l_linear = point_lights[i].ambient.w;
        float l_quadratic = point_lights[i].diffuse.w;
        vec3 l_diffuse = point_lights[i].diffuse.xyz;
        vec3 l_specular = point_lights[i].specular.xyz;
        vec3 l_color = point_lights[i].color.xyz;

        vec3 light_dir = normalize(l_position - frag_pos);
        float shadow = calculate_point_light_shadow(
            u_point_lights_shadow_map_array, frag_pos, i, l_position, l_far_plane, unit_normal
        );

        float diff = max(dot(unit_normal, light_dir), 0.0);
        vec3 reflect_dir = reflect(-light_dir, unit_normal);
        float spec = pow(max(dot(view_dir, reflect_dir), 0.0), 64);

        float distance = length(l_position - frag_pos);
        float attenuation = 1.0 / (l_constant  + l_linear * distance + l_quadratic * pow(distance, 2));

        diffuse += l_diffuse * l_color * diff * attenuation * (1.0 - shadow) * diffuse_color;
        specular += l_specular * l_color * spec * attenuation * (1.0 - shadow) * diffuse_color; // todo: maybe use specular map if possible
    }

    return diffuse + specular;
}

vec3 process_spot_lights(vec3 unit_normal, vec3 view_dir, vec3 frag_pos, vec3 diffuse_color) {
    vec3 diffuse = vec3(0.0);
    vec3 specular = vec3(0.0);

    for (uint i = 0; i < light_counts.z; ++i) {

        vec3 l_position = spot_lights[i].position.xyz;
        vec3 l_direction = spot_lights[i].direction.xyz;
        float l_cut_off = spot_lights[i].position.w;
        float l_outer_cut_off = spot_lights[i].direction.w;
        float l_constant = spot_lights[i].ambient.w;
        float l_linear = spot_lights[i].diffuse.w;
        float l_quadratic = spot_lights[i].specular.w;
        vec3 l_diffuse = spot_lights[i].diffuse.xyz;
        vec3 l_specular = spot_lights[i].specular.xyz;
        vec3 l_color = spot_lights[i].color.xyz;

        vec4 frag_pos_light_space = spot_lights[i].light_space_matrix * vec4(frag_pos, 1.0);
        vec3 light_dir = normalize(l_position - frag_pos); // direction of the light ray, not spot light itself
        float shadow = calculate_shadow(
            u_spot_lights_shadow_map_array, frag_pos_light_space, i, -light_dir, unit_normal
        );

        float diff = max(dot(unit_normal, light_dir), 0.0); 
        vec3 reflect_dir = reflect(-light_dir, unit_normal);
        float spec = pow(max(dot(view_dir, reflect_dir), 0.0), 64);

        float theta = dot(light_dir, -l_direction);
        float epsilon = l_cut_off - l_outer_cut_off;
        float intensity = clamp((theta - l_outer_cut_off) / epsilon, 0.0, 1.0);
        diff *= intensity;
        spec *= intensity;

        float distance = length(l_position - frag_pos);
        float attenuation = 1.0 / (l_constant  + l_linear * distance + l_quadratic * pow(distance, 2));

        diffuse += l_diffuse * l_color * diff * attenuation * (1.0 - shadow) * diffuse_color;
        specular += l_specular * l_color * spec * attenuation * (1.0 - shadow) * diffuse_color;
    }

    return diffuse + specular;
}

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

///////////////////////////////////////////////////////////////////

void main() {

    // basic fragment properties
    vec3 tangent_normal = texture(texture_normal, vs_out.tex_coords).rgb * 2.0 - 1.0;
    vec3 unit_normal = normalize(vs_out.tbn_mat * tangent_normal);
    // vec4 frag_base_color = calculate_base_frag_color(); 
    vec3 view_dir = normalize(camera_pos.xyz - vs_out.frag_pos);


    // PBR material properties
    vec4 albedo_base = texture(texture_albedo, vs_out.tex_coords) * material.base_color;
    float metallic = texture(texture_metallic, vs_out.tex_coords).b * material.metallic_factor;
    float roughness = texture(texture_roughness, vs_out.tex_coords).g * material.roughness_factor;
    
    float raw_ao = texture(texture_ao, vs_out.tex_coords).r;
    float ao = mix(1.0, raw_ao, material.ao_strength);
    vec3 emissive = material.emissive_color * texture(texture_emissive, vs_out.tex_coords).rgb;


    vec3 albedo = vec3(albedo_base);


    // calculate reflectance at normal incidence; if dia-electric (like plastic) use F0 
    // of 0.04 and if it's a metal, use the albedo color as F0 (metallic workflow) 
    vec3 F0 = vec3(0.04); 
    F0 = mix(F0, albedo, metallic);


    // glass rendering
    vec3 total_diffuse  = vec3(0.0);
    vec3 total_specular = vec3(0.0);
    vec3 Lo = vec3(0.0); // TODO: implement shadow mapping and using all lights types
    for (uint i = 0; i < light_counts.x; ++i) {

        vec3 l_direction = dir_lights[i].direction.xyz;
        vec3 l_color = dir_lights[i].color.xyz;



        // calculate per-light radiance
        vec3 light_dir = -l_direction;
        vec3 half_way = normalize(view_dir + light_dir);
        vec3 radiance = l_color;

        // Cook-Torrance BRDF
        float NDF = distribution_ggx(unit_normal, half_way, roughness);   
        float G   = geometry_smith(unit_normal, view_dir, light_dir, roughness);      
        vec3 F    = fresnel_schlick(max(dot(half_way, view_dir), 0.0), F0);
           
        vec3 numerator    = NDF * G * F; 
        float denominator = 4.0 * max(dot(unit_normal, view_dir), 0.0) * max(dot(unit_normal, light_dir), 0.0) + 0.0001; // + 0.0001 to prevent divide by zero
        vec3 specular = numerator / denominator;
        
        // kS is equal to Fresnel
        vec3 kS = F;
        // for energy conservation, the diffuse and specular light can't
        // be above 1.0 (unless the surface emits light); to preserve this
        // relationship the diffuse component (kD) should equal 1.0 - kS.
        vec3 kD = vec3(1.0) - kS;
        // multiply kD by the inverse metalness such that only non-metals 
        // have diffuse lighting, or a linear blend if partly metal (pure metals
        // have no diffuse light).
        kD *= 1.0 - metallic;	  

        // scale light by NdotL
        float NdotL = max(dot(unit_normal, light_dir), 0.0);        

        // add to outgoing radiance Lo
        Lo += (kD * albedo / PI + specular) * radiance * NdotL;  // note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again
    
        // glass render
        total_diffuse  += (kD * albedo / PI) * radiance * NdotL;
        total_specular += specular * radiance * NdotL;
    }

    // ambient lighting (note that the next IBL tutorial will replace 
    // this ambient lighting with environment lighting).
    vec3 ambient = DEFAULT_AMBIENT * albedo * ao;
    vec3 color = ambient + Lo;



    // glass rendering
    float surface_alpha = albedo_base.a * (1.0 - material.transmission_factor);
    vec3 F = fresnel_schlick(max(dot(unit_normal, view_dir), 0.0), F0);

    // Subtle ambient environment reflection so grazing edges catch light instead of turning black
    vec3 env_reflection = vec3(0.15) * F; 

    // Keep glass mostly transparent even at grazing angles (max ~0.25 Fresnel opacity)
    float fresnel_alpha = max(F.r, max(F.g, F.b)) * 0.25 * material.transmission_factor;

    float final_alpha = clamp(surface_alpha + fresnel_alpha + length(total_specular), 0.0, 1.0);
    color = (total_diffuse + ambient) * surface_alpha + total_specular + env_reflection + emissive;



    // HDR tonemapping
    // color = color / (color + vec3(1.0));
    // color = pow(color, vec3(1.0/2.2)); // TODO: maybe remove, but scene looks a lot more dark without it
    FragColor = vec4(color, final_alpha);






    // vec3 direction_lights_color = process_directional_lights(unit_normal, view_dir, vs_out.frag_pos, frag_base_color);
    // vec3 point_lights_color = process_point_lights(unit_normal, view_dir, vs_out.frag_pos, frag_base_color);
    // vec3 spot_lights_color = process_spot_lights(unit_normal, view_dir, vs_out.frag_pos, frag_base_color);
    // vec3 ambient_color = vec3(frag_base_color) * DEFAULT_AMBIENT;

    // vec3 result = direction_lights_color + point_lights_color + spot_lights_color + ambient_color;  
    // FragColor = vec4(result, frag_color.a);
}

