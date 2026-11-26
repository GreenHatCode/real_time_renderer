#version 460 core

layout (location = 0) in vec3 a_pos;

layout(std140, binding = 0) uniform FrameData {
    mat4 view_mat;
    mat4 projection_mat;
    vec4 camera_pos; // xyz = camera_position_, w = unused
};

uniform mat4 u_model_mat;

out vec3 v_frag_color;

void main() {
    gl_Position = projection_mat * view_mat * u_model_mat * vec4(a_pos, 1.0);
    v_frag_color = a_pos;
}