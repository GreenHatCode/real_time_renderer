#pragma once
#include "assimp_wrapper/model.h"
#include <filesystem>

namespace assimp_wrapper
{

    class ModelLoader {
        std::vector<Mesh> meshes_;
        std::vector<model_node_t> transparent_nodes_;
        std::vector<model_node_t> opaque_nodes_;
        std::vector<glm::mat4> transformation_matrices_;
        std::vector<Material> materials_;
        uint32_t vertices_count_;
        uint32_t faces_count_;

        bool height_map_fallback_;

        void process_scene(const aiScene *scene);
        void process_node(aiNode *node, const aiScene *scene, uint32_t transformation_mat_idx);
        void process_meshes(const aiScene *scene);
        void load_materials(const std::filesystem::path &path, const aiScene *scene);
        void clear_cached_data();

        inline static glm::mat4 ai_to_glm_mat(const aiMatrix4x4& m)
        {
            return glm::mat4(
                m.a1, m.b1, m.c1, m.d1,
                m.a2, m.b2, m.c2, m.d2,
                m.a3, m.b3, m.c3, m.d3,
                m.a4, m.b4, m.c4, m.d4
            );
        }

    public:
        model_t load_model(const std::filesystem::path &path, uint32_t postprocess_flags);
    };

} // namespace assimp_wrapper