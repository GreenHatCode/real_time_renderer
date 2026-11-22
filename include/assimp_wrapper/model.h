#pragma once
#include "assimp_wrapper/mesh.h"
#include "assimp/scene.h"
#include "assimp_wrapper/material.h"
#include "glm/glm.hpp"


namespace assimp_wrapper
{
    enum class ModelType { // defines which meshes model contains
        OPAQUE,
        TRANSPARENT,
        OPAQUE_AND_TRANSPARENT // general
    };

    inline const char* node_type_name(ModelType type) 
    {
        switch (type)
        {
        case ModelType::OPAQUE:
            return "OPAQUE";
        case ModelType::TRANSPARENT:
            return "TRANSPARENT";
        case ModelType::OPAQUE_AND_TRANSPARENT:
            return "OPAQUE_AND_TRANSPARENT";
        default:
            assert(false && "Unknown ModelType to get string name");
            return "";
        }
    }

    struct model_node_t {
        uint32_t mesh_idx;
        uint32_t material_idx;
        uint32_t transform_mat_idx;
    };

    struct model_t {
        std::vector<Mesh> meshes;
        std::vector<model_node_t> opaque_nodes;
        std::vector<model_node_t> transparent_nodes;
        std::vector<glm::mat4> transform_matrices;
        std::vector<Material> materials;
        uint32_t vertices_count;
        uint32_t faces_count;
        ModelType type;
        bool has_height_map;
    };

} // namespace assimp_wrapper
