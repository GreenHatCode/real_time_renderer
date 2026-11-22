#include "assimp_wrapper/model_loader.h"
#include "assimp/Importer.hpp"
#include "spdlog/spdlog.h"
#include <stack>
#include "assimp_wrapper/textures/textures_manager.h"

using namespace assimp_wrapper;

void ModelLoader::process_node(aiNode *node, const aiScene *scene, uint32_t transformation_mat_idx)
{
    for (size_t i = 0; i < node->mNumMeshes; ++i)
    {
        uint32_t mesh_idx = node->mMeshes[i];

        aiMesh *mesh = scene->mMeshes[mesh_idx];
        bool transparent = materials_[mesh->mMaterialIndex].get_opacity() < Material::OPAQUE_MESH_MATERIAL_OPACITY;
        
        model_node_t new_node{.mesh_idx=mesh_idx, .material_idx=mesh->mMaterialIndex, .transform_mat_idx=transformation_mat_idx};
        if (transparent) transparent_nodes_.push_back(new_node);
        else opaque_nodes_.push_back(new_node);
    }
}

void assimp_wrapper::ModelLoader::process_scene(const aiScene *scene)
{
    std::stack<std::pair<aiNode*, glm::mat4>> nodes;
    nodes.push({scene->mRootNode, glm::mat4(1.0f)});

    while (!nodes.empty()) {
        auto [curr_node, parent_transform] = nodes.top();
        nodes.pop();

        glm::mat4 curr_transform = parent_transform * ai_to_glm_mat(curr_node->mTransformation);

        if (curr_node->mNumMeshes > 0) {
            uint32_t transform_mat_idx = static_cast<uint32_t>(transformation_matrices_.size());
            transformation_matrices_.push_back(curr_transform);
            process_node(curr_node, scene, transform_mat_idx);
        }
        
        for (size_t i = 0; i < curr_node->mNumChildren; ++i) {
            nodes.push({curr_node->mChildren[i], curr_transform});
        }
    }   
}

void ModelLoader::process_meshes(const aiScene *scene)
{
    for (size_t i = 0; i < scene->mNumMeshes; ++i) {
        aiMesh* mesh = scene->mMeshes[i];

        if (!mesh->HasNormals()) {
            throw std::runtime_error("Assimp returned a mesh without normals");
        }

        bool has_tangents = mesh->HasTangentsAndBitangents();
        if (!has_tangents) spdlog::warn("Assimp returned a mesh without tangents or bitangents normals, the fallback is used instead");

        std::vector<vertex> vertices(mesh->mNumVertices);
        std::vector<uint32_t> indices;

        // read and push all vertices
        for (size_t i = 0; i < mesh->mNumVertices; ++i) {

            glm::vec3 position(
                mesh->mVertices[i].x,
                mesh->mVertices[i].y,
                mesh->mVertices[i].z
            );

            glm::vec3 normal(
                mesh->mNormals[i].x,
                mesh->mNormals[i].y,
                mesh->mNormals[i].z
            );

            glm::vec2 texture_coords(0.0f, 0.0f);
            if (mesh->mTextureCoords[0])
            {
                texture_coords.x = mesh->mTextureCoords[0][i].x;
                texture_coords.y = mesh->mTextureCoords[0][i].y;
            }

            
            // read and push all tangents and bitangents
            // in case tangent and bitangent are absent
            // we consider that the model will not use normal mapping
            // or textures at all (only base color is used)
            glm::vec3 tangent(ABSENT_TANGENT_VALUE), bitangent(ABSENT_BITANGENT_VALUE);
            if (has_tangents) {
                tangent = glm::vec3(mesh->mTangents[i].x, mesh->mTangents[i].y, mesh->mTangents[i].z);
                bitangent = glm::vec3(mesh->mBitangents[i].x, mesh->mBitangents[i].y, mesh->mBitangents[i].z);
            }

            vertices[i] = vertex{
                .position = position,
                .normal = normal,
                .tex_coords = texture_coords,
                .tangent = tangent,
                .bitangent = bitangent
            };
        }

        // read and push all indices
        for (size_t i = 0; i < mesh->mNumFaces; ++i) {
            aiFace face = mesh->mFaces[i];
            for (size_t j = 0; j < face.mNumIndices; ++j) {
                indices.push_back(face.mIndices[j]);
            }
        }

        vertices_count_ += mesh->mNumVertices;
        faces_count_ += mesh->mNumFaces;

        meshes_.emplace_back(vertices, indices);
    }
}

void ModelLoader::load_materials(const std::filesystem::path &path, const aiScene *scene)
{
    TexturesManager manager(path.parent_path(), scene);

    for (size_t i = 0; i < scene->mNumMaterials; ++i) {
        aiMaterial *material_ptr = scene->mMaterials[i];

        aiColor4D color{1.0f};
        material_ptr->Get(AI_MATKEY_COLOR_DIFFUSE, color);

        float opacity = 1.0f;
        if (material_ptr->Get(AI_MATKEY_OPACITY, opacity) != AI_SUCCESS) {
            opacity = color.a; 
        } else {
            color.a = opacity;
        }

        aiString mat_name;
        material_ptr->Get(AI_MATKEY_NAME, mat_name);
        spdlog::info("Loaded Material: {} | Opacity: {}", mat_name.C_Str(), color.a);
        
        std::shared_ptr<Texture2D> ambient = manager.load_material_texture(material_ptr, aiTextureType::aiTextureType_AMBIENT);
        std::shared_ptr<Texture2D> diffuse = manager.load_material_texture(material_ptr, aiTextureType::aiTextureType_DIFFUSE);
        std::shared_ptr<Texture2D> specular = manager.load_material_texture(material_ptr, aiTextureType::aiTextureType_SPECULAR);
        std::shared_ptr<Texture2D> height = manager.load_material_texture(material_ptr, aiTextureType::aiTextureType_HEIGHT);
        
        height_map_flag_ |= !height->is_fallback_used();

        materials_.emplace_back(glm::vec4(color.r, color.g, color.b, color.a), ambient, diffuse, specular, height);
    }
}

void assimp_wrapper::ModelLoader::clear_cached_data()
{
    meshes_.clear();
    opaque_nodes_.clear();
    transparent_nodes_.clear();
    transformation_matrices_.clear();
    materials_.clear();
    vertices_count_ = 0;
    faces_count_ = 0;

    height_map_flag_ = false;
}

model_t ModelLoader::load_model(const std::filesystem::path &path, uint32_t postprocess_flags)
{
    clear_cached_data();

    Assimp::Importer importer;
    const aiScene *scene = importer.ReadFile(
        path.string(),
        postprocess_flags
    );

    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        spdlog::error("ASSIMP:{}", importer.GetErrorString());
        throw std::runtime_error(importer.GetErrorString());
    }

    spdlog::info("Loading model:{} mRootNode->mNumChildren={} mNumMeshes[]={}, mNumMaterials[]={}", 
        path.c_str(), scene->mRootNode->mNumChildren, scene->mNumMeshes, scene->mNumMaterials);



    load_materials(path, scene); // load all meterials once
    process_scene(scene);
    process_meshes(scene);


    int32_t opaque_materials_count = std::count_if(  // how many transparent and opaque materials 
        materials_.cbegin(), 
        materials_.cend(), 
        [](const Material& m) { 
            return m.get_opacity() >= Material::OPAQUE_MESH_MATERIAL_OPACITY;
        }
    );

    ModelType loaded_model_type = ModelType::OPAQUE_AND_TRANSPARENT;
    int32_t transparent_materials_count = scene->mNumMaterials - opaque_materials_count;
    if (opaque_materials_count <= 0) { loaded_model_type = ModelType::TRANSPARENT; opaque_materials_count = 0; }
    else if (transparent_materials_count <= 0) { loaded_model_type = ModelType::OPAQUE; transparent_materials_count = 0; }

    spdlog::info("Loaded model:{}, model_type={}", path.c_str(), node_type_name(loaded_model_type));

    return {
        .meshes=std::move(meshes_),
        .opaque_nodes=std::move(opaque_nodes_),
        .transparent_nodes=std::move(transparent_nodes_),
        .transform_matrices=std::move(transformation_matrices_),
        .materials=std::move(materials_),
        .vertices_count=vertices_count_,
        .faces_count=faces_count_,
        .type=loaded_model_type,
        .has_height_map=height_map_flag_
    };
}
