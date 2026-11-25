#pragma once 
#include "scene/lights/light_base.h"
#include "scene/physical_objects/model_object.h"

namespace scene::lights
{
    class PointLight final: public LightBase {
        glm::vec3 position_;
        std::string name_;
        LightType type_;
        std::shared_ptr<scene::physical_objects::ModelObject> light_sphere_;

        glm::vec3 color_rgb_;

        // attenuation parameters
        float linear_;
        float quadratic_;

        mutable glm::mat4 proj_mat_;

        float calculate_far_plane(float threshold = 1.0f / 256.0f) const;

        inline static constexpr size_t VIEW_COUNT = 6;

    public:
        PointLight(
            const std::string& name, 
            const std::shared_ptr<scene::physical_objects::ModelObject>& sphere_model, 
            glm::vec3 position = glm::vec3(0.0f, 0.0f, 0.0f),  
            glm::vec3 rgb_color = glm::vec3(1.0f, 1.0f, 1.0f),
            glm::vec3 ambient = glm::vec3(0.05f, 0.05f, 0.05f), 
            glm::vec3 diffuse = glm::vec3(0.8f, 0.8f, 0.8f), 
            glm::vec3 specular = glm::vec3(1.0f, 1.0f, 1.0f), 
            float linear = 0.09f, 
            float quadratic = 0.032f
        );
        std::string get_name() const override;
        LightType get_type() const override;
        void write_ubo_data(renderer::ShadersUBOManager::LightsUBOWriter& writer) const override;

        void set_color(glm::vec3 rgb_color) override;
        glm::vec3 get_color() const override;
        void set_position(glm::vec3 position);
        glm::vec3 get_position() const;  
        void set_linear(float value);
        float get_linear() const;
        void set_quadratic(float value);
        float get_quadratic() const;

        // shadow mapping
        size_t get_view_count() const override;
        glm::mat4 view_matrix(size_t face_idx = 0) const override;
        glm::mat4 projection_matrix(float framebuffer_width, float framebuffer_height) const override;

        std::shared_ptr<scene::physical_objects::ModelObject> get_model_ptr() const override;
    };

} // namespace scene::lights
