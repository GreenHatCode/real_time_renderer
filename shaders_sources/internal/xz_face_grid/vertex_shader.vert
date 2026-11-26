#version 460 core

layout (location = 0) in vec3 a_pos;

layout(std140, binding = 0) uniform FrameData {
    mat4 view_mat;
    mat4 projection_mat;
    vec4 camera_pos; // xyz = camera_position_, w = unused
};

uniform mat4 u_model_mat;

out vec3 v_frag_pos;

void main() {
    vec4 world_pos = u_model_mat * vec4(a_pos, 1.0);
    v_frag_pos = world_pos.xyz;
    gl_Position = projection_mat * view_mat * world_pos;
}