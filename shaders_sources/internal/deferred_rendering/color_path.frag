#version 460 core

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


in VSOut {
    vec2 tex_coords;
} vs_out;

out vec4 FragColor;


// shadow mapping
layout (binding = 0) uniform sampler2DArray u_directional_lights_shadow_map_array;
layout (binding = 1) uniform sampler2DArray u_spot_lights_shadow_map_array; 
layout (binding = 2) uniform samplerCubeArray u_point_lights_shadow_map_array; 

// textures
layout (binding = 3) uniform sampler2D frag_coords_texture;
layout (binding = 4) uniform sampler2D frag_normal_texture;
layout (binding = 5) uniform sampler2D frag_color_texture;
layout (binding = 6) uniform sampler2D ambient_occlusion_texture;
layout (binding = 7) uniform sampler2D depth_buffer_texture;

vec3 process_directional_lights(vec3, vec3, vec3, vec3);
vec3 process_point_lights(vec3, vec3, vec3, vec3);
vec3 process_spot_lights(vec3, vec3, vec3, vec3);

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

void main() {

    if (texture(depth_buffer_texture, vs_out.tex_coords).r >= 1.0) discard;

    vec3 frag_pos = texture(frag_coords_texture, vs_out.tex_coords).rgb;
    vec3 unit_normal = texture(frag_normal_texture, vs_out.tex_coords).rgb; // normalized in g-buffer shader
    vec4 frag_color = texture(frag_color_texture, vs_out.tex_coords).rgba;
    vec3 view_dir = normalize(camera_pos.xyz - frag_pos);
    float ambient_occlusion = texture(ambient_occlusion_texture, vs_out.tex_coords).r;

    vec3 direction_lights_color = process_directional_lights(unit_normal, view_dir, frag_pos, frag_color.rgb);
    vec3 point_lights_color = process_point_lights(unit_normal, view_dir, frag_pos, frag_color.rgb);
    vec3 spot_lights_color = process_spot_lights(unit_normal, view_dir, frag_pos, frag_color.rgb);
    vec3 ambient_color = vec3(frag_color) * DEFAULT_AMBIENT * ambient_occlusion;

    vec3 result = direction_lights_color + point_lights_color + spot_lights_color + ambient_color;  
    FragColor = vec4(result, frag_color.a);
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
