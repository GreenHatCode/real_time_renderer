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

layout(std140, binding = 1) uniform LightsData {
    GPUDirectionalLight dir_lights[MAX_LIGHTS_PER_TYPE];
    GPUPointLight       point_lights[MAX_LIGHTS_PER_TYPE];
    GPUSpotLight        spot_lights[MAX_LIGHTS_PER_TYPE];
    ivec4               light_counts; // x = dir, y = point, z = spot, w = unused
};

uniform uint point_idx;

in vec3 v_world_frag_pos;

out vec4 FragColor;

void main() {

    float light_dist = length(v_world_frag_pos - point_lights[point_idx].position.xyz);
    light_dist = light_dist / point_lights[point_idx].specular.w;
    gl_FragDepth = light_dist;
}