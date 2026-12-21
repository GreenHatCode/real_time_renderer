#include "assimp_wrapper/model_loader.h"
#include "spdlog/spdlog.h"
#include <stack>
#include "assimp_wrapper/textures/textures_manager.h"
#include "assimp/GltfMaterial.h"

using namespace assimp_wrapper;

void ModelLoader::process_node(aiNode *node, const aiScene *scene, uint32_t transformation_mat_idx)
{
    for (size_t i = 0; i < node->mNumMeshes; ++i)
    {
        uint32_t mesh_idx = node->mMeshes[i];

        aiMesh *mesh = scene->mMeshes[mesh_idx];        
        model_node_t new_node{.mesh_idx=mesh_idx, .material_idx=mesh->mMaterialIndex, .transform_mat_idx=transformation_mat_idx};
        
        if (materials_[mesh->mMaterialIndex].is_transparent()) transparent_nodes_.push_back(new_node);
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
        Material::pbr_material_properties material_properties;

        aiColor4D base_color{1.0f};
        if (material_ptr->Get(AI_MATKEY_COLOR_DIFFUSE, base_color) != AI_SUCCESS) {
            material_ptr->Get(AI_MATKEY_COLOR_DIFFUSE, base_color);
        }

        float opacity = 1.0f;
        if (material_ptr->Get(AI_MATKEY_OPACITY, opacity) == AI_SUCCESS) {
            base_color.a = opacity;
        }


        // handling glass-like materials from glTF
        float transmission_factor = 0.0f;
        material_ptr->Get(AI_MATKEY_TRANSMISSION_FACTOR, transmission_factor);
        material_properties.has_transmission_tex = material_ptr->GetTextureCount(aiTextureType_TRANSMISSION) > 0;
        if (material_properties.has_transmission_tex && transmission_factor <= 0.00001f) transmission_factor = 1.0f;


        bool is_alpha_blend = false;
        aiString alpha_mode;
        if (material_ptr->Get(AI_MATKEY_GLTF_ALPHAMODE, alpha_mode) == AI_SUCCESS) {
            std::string mode = alpha_mode.C_Str();
            if (mode == "OPAQUE") {
                base_color.a = 1.0f;
                material_properties.alpha_mode = Material::AlphaMode::OPAQUE;
            } else if (mode == "MASK") {
                material_properties.alpha_mask = true;
                material_ptr->Get(AI_MATKEY_GLTF_ALPHACUTOFF, material_properties.alpha_cutoff);
                material_properties.alpha_mode = Material::AlphaMode::MASK;
            }
            else if (mode == "BLEND") {
                is_alpha_blend = true;
                material_properties.alpha_mode = Material::AlphaMode::BLEND;
            }
        }

        bool is_transmissive = (transmission_factor > 0.0f) || material_properties.has_transmission_tex;
        material_properties.is_transparent = is_alpha_blend || is_transmissive;
        material_properties.transmission_factor = transmission_factor;
        material_properties.base_color = glm::vec4(base_color.r, base_color.g, base_color.b, base_color.a);

        auto albedo = manager.load_material_texture(
            material_ptr, {aiTextureType_BASE_COLOR, aiTextureType_DIFFUSE}, true);
        auto normal = manager.load_material_texture(
            material_ptr, {aiTextureType_NORMALS, aiTextureType_HEIGHT}, false);
        auto metallic = manager.load_material_texture(material_ptr, {aiTextureType_METALNESS}, false);
        auto roughness = manager.load_material_texture(material_ptr, {aiTextureType_DIFFUSE_ROUGHNESS}, false);
        auto ao = manager.load_material_texture(
            material_ptr, {aiTextureType_LIGHTMAP, aiTextureType_AMBIENT_OCCLUSION, aiTextureType_AMBIENT}, false);
        auto emissive = manager.load_material_texture(
            material_ptr, {aiTextureType_EMISSIVE, aiTextureType_EMISSION_COLOR}, true);
       
        auto height = manager.load_material_texture(material_ptr, {aiTextureType_HEIGHT}, false);
        height_map_fallback_ = height_map_fallback_ && height->is_fallback_used();
        
        if (material_ptr->Get(AI_MATKEY_METALLIC_FACTOR, material_properties.metallic_factor) != AI_SUCCESS) {
            material_properties.metallic_factor = metallic->is_fallback_used() ? 0.0f : 1.0f; // fallback for obj files
        }

        if (material_ptr->Get(AI_MATKEY_ROUGHNESS_FACTOR, material_properties.roughness_factor) != AI_SUCCESS) {
            float shininess = 0.0f;
            if (material_ptr->Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS && shininess > 0.0f) {
                material_properties.roughness_factor = glm::clamp(std::sqrt(2.0f / (shininess + 2.0f)), 0.05f, 1.0f);
            } else {
                material_properties.roughness_factor = roughness->is_fallback_used() ? 0.7f : 1.0f;
            }
        }

        aiColor3D emissive_col{0.0f};
        if (material_ptr->Get(AI_MATKEY_COLOR_EMISSIVE, emissive_col) == AI_SUCCESS) {
            material_properties.emissive_color = glm::vec3(emissive_col.r, emissive_col.g, emissive_col.b);
        }
        // if an emissive texture exists but factor was 0, default factor to 1
        if (!emissive->is_fallback_used() && material_properties.emissive_color == glm::vec3(0.0f)) {
            material_properties.emissive_color = glm::vec3(1.0f);
        }
        // see KHR_materials_emissive_strength (defaults to 1.0 if extension is absent)
        float emissive_strength = 1.0f;
#ifdef AI_MATKEY_EMISSIVE_INTENSITY
        if (material_ptr->Get(AI_MATKEY_EMISSIVE_INTENSITY, emissive_strength) == AI_SUCCESS) {
            material_properties.emissive_color *= emissive_strength;
        }
#endif

        int two_sided = 0;
        if (material_ptr->Get(AI_MATKEY_TWOSIDED, two_sided) == AI_SUCCESS) {
            material_properties.double_sided = (two_sided != 0);
        }
        
        materials_.emplace_back(
            material_properties, albedo, normal, metallic, roughness, ao, emissive, height);
   
        aiString mat_name;
        material_ptr->Get(AI_MATKEY_NAME, mat_name);
        std::stringstream ss;
        ss << base_color.r << " " << base_color.g << " " << base_color.b << " " << base_color.a;
        spdlog::info("Loaded Material: {} | Base color RGBA: ({}) | is_transparent: {} | transmission_factor: {}", 
            mat_name.C_Str(), ss.str(), std::to_string(material_properties.is_transparent), material_properties.transmission_factor);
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

    height_map_fallback_ = true;
}

model_t ModelLoader::load_model(const std::filesystem::path &path, uint32_t postprocess_flags)
{
    loaded_scene_t loaded = read_scene(path, postprocess_flags, 0);
    return build_model(loaded);
}

model_t assimp_wrapper::ModelLoader::build_model(const loaded_scene_t &loaded)
{
    clear_cached_data();

    auto scene = loaded.scene;
    auto path = loaded.path;

    spdlog::info("Loading model:{} mRootNode->mNumChildren={} mNumMeshes[]={}, mNumMaterials[]={}", 
    path.c_str(), scene->mRootNode->mNumChildren, scene->mNumMeshes, scene->mNumMaterials);

    load_materials(path, scene); // load all meterials once
    process_scene(scene);
    process_meshes(scene);

    size_t opaque_materials = 0, transparent_materials = 0;
    auto counter_lambda = [&opaque_materials, &transparent_materials](const auto& m) { m.is_transparent() ? ++transparent_materials : ++opaque_materials; };
    std::for_each(materials_.begin(), materials_.end(), counter_lambda);

    ModelType loaded_model_type = ModelType::OPAQUE_AND_TRANSPARENT;
    if (opaque_materials == 0) { loaded_model_type = ModelType::TRANSPARENT; }
    else if (transparent_materials == 0) { loaded_model_type = ModelType::OPAQUE; }

    model_t model {
        .meshes=std::move(meshes_),
        .opaque_nodes=std::move(opaque_nodes_),
        .transparent_nodes=std::move(transparent_nodes_),
        .transform_matrices=std::move(transformation_matrices_),
        .materials=std::move(materials_),
        .vertices_count=vertices_count_,
        .faces_count=faces_count_,
        .type=loaded_model_type,
        .has_height_map=!height_map_fallback_
    };
    spdlog::info("Loaded model:{}, model_type={}, has_height_map={}", path.c_str(), node_type_name(model.type), std::to_string(model.has_height_map).c_str());

    return model;
}

loaded_scene_t assimp_wrapper::ModelLoader::read_scene(const std::filesystem::path &path, uint32_t postprocess_flags, size_t path_hash)
{
    auto importer = std::make_unique<Assimp::Importer>();
    const aiScene* scene = importer->ReadFile(path.string(), postprocess_flags);

    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        spdlog::error("ASSIMP worker:{}", importer->GetErrorString());
        throw std::runtime_error(importer->GetErrorString());
    }

    return loaded_scene_t{
        .path_hash = path_hash,
        .path = path,
        .importer=std::move(importer),
        .scene = scene
    };
}
