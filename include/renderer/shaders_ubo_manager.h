#pragma once
#include "glm/glm.hpp"
#include "opengl.h"

namespace renderer {

    class ShadersUBOManager {
    public: // lights structs
        struct GPUDirectionalLight {
            glm::vec4 direction; // xyz = direction
            glm::vec4 ambient;   // xyz = ambient
            glm::vec4 diffuse;   // xyz = diffuse
            glm::vec4 specular;  // xyz = specular
            glm::vec4 color;     // xyz = color
            glm::mat4 light_space_mat; // light's projection_mat * view_mat
        };

        struct GPUPointLight {
            glm::vec4 position;  // xyz = position, w = constant
            glm::vec4 ambient;   // xyz = ambient,  w = linear
            glm::vec4 diffuse;   // xyz = diffuse,  w = quadratic
            glm::vec4 specular;  // xyz = specular, w = far_plane
            glm::vec4 color;     // xyz = color
            glm::mat4 light_space_mat; // light's projection_mat * view_mat
        };

        struct GPUSpotLight {
            glm::vec4 position;  // xyz = position,  w = cut_off
            glm::vec4 direction; // xyz = direction, w = outer_cut_off
            glm::vec4 ambient;   // xyz = ambient,   w = constant
            glm::vec4 diffuse;   // xyz = diffuse,   w = linear
            glm::vec4 specular;  // xyz = specular,  w = quadratic
            glm::vec4 color;     // xyz = color
            glm::mat4 light_space_mat; // light's projection_mat * view_mat
        };

        inline static constexpr int32_t MAX_LIGHTS_PER_TYPE = 10;

    public:
        struct FrameUBOData {
            glm::mat4 view_mat;
            glm::mat4 projection_mat;
            glm::vec4 camera_pos;
        };

        struct LightsUBOData {
            GPUDirectionalLight dir_lights[MAX_LIGHTS_PER_TYPE];
            GPUPointLight point_lights[MAX_LIGHTS_PER_TYPE];
            GPUSpotLight spot_lights[MAX_LIGHTS_PER_TYPE];
            glm::ivec4 light_counts; // x = dir, y = point, z = spot
        };

        struct LightsUBOWriter {
            LightsUBOData& data;
            uint32_t dir_count = 0;
            uint32_t point_count = 0;
            uint32_t spot_count = 0;
        };

        ShadersUBOManager();

        ShadersUBOManager(const ShadersUBOManager& rhs) = delete;
        ShadersUBOManager& operator=(const ShadersUBOManager& rhs) = delete;
        ShadersUBOManager(ShadersUBOManager&& rhs) = delete;
        ShadersUBOManager& operator=(ShadersUBOManager&& rhs) = delete;

        void upload_frame_ubo_data(const FrameUBOData& data);
        void upload_lights_ubo_data(const LightsUBOData& data);

        ~ShadersUBOManager();

    private:
        GLuint frame_ubo_;
        GLuint lights_ubo_;


    };

} // namespace renderer
