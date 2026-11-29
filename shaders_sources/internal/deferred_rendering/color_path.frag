#version 460 core

in VSOut {
    vec2 tex_coords;
} vs_out;

out vec4 FragColor;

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
const float DEFAULT_AMBIENT = 0.3;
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

// shadow mapping
layout (binding = 0) uniform sampler2DArray u_directional_lights_shadow_map_array;
layout (binding = 1) uniform sampler2DArray u_spot_lights_shadow_map_array; 
layout (binding = 2) uniform samplerCubeArray u_point_lights_shadow_map_array; 

// textures
layout (binding = 3) uniform sampler2D frag_coords_texture;
layout (binding = 4) uniform sampler2D frag_normal_texture;
layout (binding = 5) uniform sampler2D frag_color_texture;
layout (binding = 16) uniform sampler2D frag_orm_texture;
layout (binding = 17) uniform sampler2D frag_emissive_texture;
layout (binding = 6) uniform sampler2D ambient_occlusion_texture;
layout (binding = 7) uniform sampler2D depth_buffer_texture;

///////////////////////////////////////////////////////////////////
//                  Shadows calculation functions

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


///////////////////////////////////////////////////////////////////
//                          PBR functions

float distribution_ggx(vec3 normal, vec3 halfway_dir, float roughness) {
    float a = roughness * roughness;
    float a2 = a*a;
    float normal_dot_halfway = max(dot(normal, halfway_dir), 0.0);
    float normal_dot_halfway2 = normal_dot_halfway * normal_dot_halfway;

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

float visibility_smith_ggx_correlated(float normal_dot_view, float normal_dot_light, float roughness) {
    float a2 = roughness * roughness * roughness * roughness;
    float GGXV = normal_dot_light * sqrt(normal_dot_view * normal_dot_view * (1.0 - a2) + a2);
    float GGXL = normal_dot_view * sqrt(normal_dot_light * normal_dot_light * (1.0 - a2) + a2);
    return 0.5 / max(GGXV + GGXL, 1e-5);
}

vec3 fresnel_schlick(float cos_theta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

vec3 crook_torrance_brdf(PBRParams params, vec3 normal, vec3 half_way, vec3 view_dir, vec3 light_dir) {

    float normal_dot_view = max(dot(normal, view_dir), 0.0);
    float normal_dot_light = max(dot(normal, light_dir), 0.0);

    float NDF = distribution_ggx(normal, half_way, params.roughness);   
    float V = visibility_smith_ggx_correlated(normal_dot_view, normal_dot_light, params.roughness);      
    vec3 F = fresnel_schlick(max(dot(half_way, view_dir), 0.0), params.f0);

    return NDF * V * F; // specular
}

vec3 calculate_diffuse(PBRParams params, vec3 half_way, vec3 view_dir) {
    // kS is equal to Fresnel
    // according to energy conservation kS + kD = 1.0
    vec3 kD = vec3(1.0) - fresnel_schlick(max(dot(half_way, view_dir), 0.0), params.f0);
    // multiply kD by the inverse metalness such that only non-metals 
    // have diffuse lighting, or a linear blend if partly metal (pure metals have no diffuse light)
    kD *= 1.0 - params.metallic;	  
    vec3 diffuse = kD * params.albedo / PI;

    return diffuse;
}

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

PBRReturn pbr_dir_lights_radiance(PBRParams params, vec3 view_dir, vec3 normal, vec3 frag_pos) {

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

        // skip lights that has no effect on fragment
        float normal_dot_light = max(dot(normal, light_dir), 0.0);
        if (normal_dot_light <= 0.0) continue;

        vec4 frag_pos_light_space = dir_lights[i].light_space_matrix * vec4(frag_pos, 1.0);
        float shadow = calculate_shadow(
            u_directional_lights_shadow_map_array, frag_pos_light_space, i, l_direction, normal
        );

        radiance *= (1.0 - shadow);

        vec3 specular = crook_torrance_brdf(params, normal, half_way, view_dir, light_dir);	  
        vec3 diffuse = calculate_diffuse(params, half_way, view_dir);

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
        float attenuation = 1.0 / (l_constant  + l_linear * distance + l_quadratic * distance * distance);
        vec3 radiance = l_color * attenuation;

        // skip lights that has no effect on fragment
        float normal_dot_light = max(dot(normal, light_dir), 0.0);
        if (normal_dot_light <= 0.0) continue;

        float shadow = calculate_point_light_shadow(
            u_point_lights_shadow_map_array, frag_pos, i, l_position, l_far_plane, normal
        );

        radiance *= (1.0 - shadow);

        vec3 specular = crook_torrance_brdf(params, normal, half_way, view_dir, light_dir);
        vec3 diffuse = calculate_diffuse(params, half_way, view_dir);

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
        vec3 light_dir = normalize(l_position - frag_pos); // normalized on cpu side
        vec3 half_way = normalize(view_dir + light_dir);

        float distance = length(l_position - frag_pos);
        float attenuation = 1.0 / (l_constant  + l_linear * distance + l_quadratic * distance * distance);
        vec3 radiance = l_color * attenuation;

        float theta = dot(light_dir, -l_direction);
        float epsilon = l_cut_off - l_outer_cut_off;
        float intensity = clamp((theta - l_outer_cut_off) / epsilon, 0.0, 1.0);

        // skip lights that has no effect on fragment
        float normal_dot_light = max(dot(normal, light_dir), 0.0);
        if (normal_dot_light <= 0.0 || intensity <= 0.0) continue;

        vec4 frag_pos_light_space = spot_lights[i].light_space_matrix * vec4(frag_pos, 1.0);
        float shadow = calculate_shadow(
            u_spot_lights_shadow_map_array, frag_pos_light_space, i, -light_dir, normal
        );

        radiance *= intensity;
        radiance *= (1.0 - shadow);

        vec3 specular = crook_torrance_brdf(params, normal, half_way, view_dir, light_dir);
        vec3 diffuse = calculate_diffuse(params, half_way, view_dir);

        // glass render
        result.total_diffuse  += diffuse * radiance * normal_dot_light;
        result.total_specular += specular * radiance * normal_dot_light;
    }

    return result;
}
///////////////////////////////////////////////////////////////////

void main() {

    // discard fragments that contain only background data (ther)
    if (texture(depth_buffer_texture, vs_out.tex_coords).r >= 1.0) discard;

    /*
        clamping, multiplicatoin and other convertions like normalize()
        are done on geometry stage in fragment shader.

        To use fragment data, just sample it 
        from the appropriate texture channel
    */
    
    vec3 frag_pos = texture(frag_coords_texture, vs_out.tex_coords).rgb;
    vec3 unit_normal = texture(frag_normal_texture, vs_out.tex_coords).rgb; // normalized in g-buffer shader
    vec4 albedo_base = texture(frag_color_texture, vs_out.tex_coords).rgba;
    vec3 view_dir = normalize(camera_pos.xyz - frag_pos);


    // PBR material properties
    PBRParams params;
    params.albedo = vec3(albedo_base);
    params.metallic = texture(frag_orm_texture, vs_out.tex_coords).b;
    params.roughness = texture(frag_orm_texture, vs_out.tex_coords).g;
    params.ao = texture(frag_orm_texture, vs_out.tex_coords).r;
    params.emissive = texture(frag_emissive_texture, vs_out.tex_coords).rgb;


    // calculate reflectance at normal incidence; if dia-electric (like plastic) use F0 
    // of 0.04 and if it's a metal, use the albedo color as F0 (metallic workflow) 
    params.f0 = mix(DIA_ELECTRIC_F0, params.albedo, params.metallic);

    // compute each light impact
    PBRReturn dir_lights_impact = pbr_dir_lights_radiance(params, view_dir, unit_normal, frag_pos);
    PBRReturn point_lights_impact = pbr_point_lights_radiance(params, view_dir, unit_normal, frag_pos);
    PBRReturn spot_lights_impact = pbr_spot_lights_radiance(params, view_dir, unit_normal, frag_pos);

    PBRReturn result_impact;
    result_impact.total_diffuse = dir_lights_impact.total_diffuse + point_lights_impact.total_diffuse + spot_lights_impact.total_diffuse;
    result_impact.total_specular = dir_lights_impact.total_specular + point_lights_impact.total_specular + spot_lights_impact.total_specular;

    // ambient lighting (note that the next IBL tutorial will replace 
    // this ambient lighting with environment lighting).
    vec3 ambient = DEFAULT_AMBIENT * params.albedo * params.ao * (1.0 - params.metallic);

    /* 
        as this is color path of deferred renderer
        we redner only opaque meshes. So, code
        that is used to render transparent surfaces
        like glass is absent

        It is in forward path shaders
    */

    float final_alpha = clamp(albedo_base.a + length(result_impact.total_specular), 0.0, 1.0);
    vec3 color = (result_impact.total_diffuse + ambient) * albedo_base.a + result_impact.total_specular + params.emissive;

    color = pbr_neutral_tone_mapping(color);
    FragColor = vec4(color, final_alpha);
}

