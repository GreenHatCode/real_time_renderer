#pragma once
#include "shader/shader.h"
#include <memory>
#include "assimp_wrapper/textures/texture_2d.h"

namespace assimp_wrapper {

    class Material final {
    public:
        inline static constexpr float OPAQUE_MESH_MATERIAL_OPACITY = 1.0f;
        enum class AlphaMode {
            OPAQUE,
            MASK,
            BLEND
        };

        
        struct pbr_material_properties {
            glm::vec4 base_color{1.0f};
            glm::vec3 emissive_color{0.0f};
            float metallic_factor = 0.0f;
            float roughness_factor = 1.0f;
            float ao_strength = 1.0f;
            float alpha_cutoff = 0.5f;
            bool double_sided = false;
            bool alpha_mask = false;
            bool is_transparent = false;
            float transmission_factor = 0.0f;

            // internal and aren't used in shaders
            AlphaMode alpha_mode = AlphaMode::OPAQUE;
            bool has_transmission_tex = false;
        };

    private:
        pbr_material_properties properties_;
        
        std::shared_ptr<Texture2D> albedo_texture_;    // sRGB
        std::shared_ptr<Texture2D> normal_texture_;    // linear
        std::shared_ptr<Texture2D> metallic_texture_;  // linear (B channel)
        std::shared_ptr<Texture2D> roughness_texture_; // linear (G channel)
        std::shared_ptr<Texture2D> ao_texture_;        // linear (R channel)
        std::shared_ptr<Texture2D> emissive_texture_;  // sRGB
        std::shared_ptr<Texture2D> height_texture_;

    /*
        struct in GLSL
        
        struct Material {
            vec4 base_color;
            vec3 emissive_color;
            float metallic_factor;
            float roughness_factor;
            float ao_strength;
            float alpha_cutoff;
            int alpha_mask;    
        };
        
        uniform Material material;

    */

    public:
        Material(
            const pbr_material_properties& properties,
            std::shared_ptr<Texture2D> albedo,
            std::shared_ptr<Texture2D> normal,
            std::shared_ptr<Texture2D> metallic,
            std::shared_ptr<Texture2D> roughness,
            std::shared_ptr<Texture2D> ao,
            std::shared_ptr<Texture2D> emissive,
            std::shared_ptr<Texture2D> height
        );
        float get_opacity() const;
        bool is_double_sided() const;
        bool is_transparent() const;
        void bind(Shader &shader) const;
    };
    
}

