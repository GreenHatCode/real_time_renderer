#pragma once
#include <unordered_map>
#include <filesystem>
#include <vector>
#include "assimp_wrapper/material.h"
#include "spdlog/spdlog.h"
#include "assimp/scene.h"
#include "assimp/material.h"
#include "assimp_wrapper/textures/texture_2d.h"
#include <utility>

namespace assimp_wrapper {

    class TexturesManager final {
        struct gl_texture_formats {
            GLenum format;
            GLenum internal_format;
        };

        struct TextureKeyHash {
            template <typename T>
            std::size_t operator()(const std::pair<T, bool>& key) const noexcept {
                std::size_t h1 = std::hash<T>{}(key.first);
                std::size_t h2 = std::hash<bool>{}(key.second);
                return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
            }
        };

        std::unordered_map<std::pair<const aiTexture*, bool>, std::shared_ptr<Texture2D>, TextureKeyHash> embedded_textures_;
        std::unordered_map<std::pair<std::filesystem::path, bool>, std::shared_ptr<Texture2D>, TextureKeyHash> file_textures_;
        std::filesystem::path model_base_dir_;
        const aiScene *scene_;
    
        std::shared_ptr<Texture2D> load_embedded_texture(const aiTexture *texture_ptr, const aiTextureType type, bool is_srgb);
        std::shared_ptr<Texture2D> load_file_texture(const std::filesystem::path file, const aiTextureType type, bool is_srgb);
        std::shared_ptr<Texture2D> generate_fallback_texture(const aiTextureType type);
        bool starts_with(const std::string& str, const std::string& prefix);
        std::filesystem::path make_texture_path(const std::filesystem::path& directory, aiString const& texture_file);
        gl_texture_formats select_gl_formats(int components_number, bool is_srgb);

        inline static std::string types_vector_to_str(const std::vector<aiTextureType>& types) {
            std::ostringstream ss;
            ss << '[';
            for (auto&& t : types) {
                ss << aiTextureTypeToString(t) << " ";
            }
            ss << ']';
            return ss.str();
        }

    public:
        TexturesManager(const std::filesystem::path &model_base_dir, const aiScene *scene);
        std::shared_ptr<Texture2D> load_material_texture(aiMaterial *material, std::vector<aiTextureType> texture_types, bool is_srgb);
    };

} // namespace assimp_wrapper