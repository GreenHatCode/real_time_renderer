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
        
        inline static gl_texture_formats select_gl_formats(int components_number, bool is_srgb) {
            switch (components_number) {
            case 1:
                // single-channel data maps (AO, height, roughness) are always linear
                return { GL_RED, GL_R8 };
            case 2:
                return { GL_RG, GL_RG8 };
            case 3:
                return { GL_RGB, is_srgb ? GL_SRGB8 : GL_RGB8 };
            case 4:
                return { GL_RGBA, is_srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8 };
            default:
                spdlog::error("Unsupported component count: {}", components_number);
                throw std::runtime_error("Unsupported texture component count");
            }
        }

        inline static const char* const gl_format_to_c_str(GLenum format) {
            switch (format)
            {
            case GL_RED: return "GL_RED";
            case GL_R8: return "GL_R8";
            case GL_RG: return "GL_RG";
            case GL_RG8: return "GL_RG8";
            case GL_RGB: return "GL_RGB";
            case GL_SRGB8: return "GL_SRGB8";
            case GL_RGB8: return "GL_RGB8";
            case GL_RGBA: return "GL_RGBA";
            case GL_SRGB8_ALPHA8: return "GL_SRGB8_ALPHA8";
            case GL_RGBA8: return "GL_RGBA8";
            default:
                spdlog::error("Unknown gl format to convert: {}", static_cast<int>(format));
                assert(false);
                return "unknown format";
            }
        }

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