#include "assimp_wrapper/textures/textures_manager.h"
#include "assimp/scene.h"
#include "stb_image.h"
#include "assimp/material.h"


using namespace assimp_wrapper;

TexturesManager::TexturesManager(const std::filesystem::path &model_base_dir, const aiScene *scene)
    : model_base_dir_(model_base_dir), scene_(scene)
{
}

std::shared_ptr<Texture2D> TexturesManager::load_material_texture(aiMaterial *material, std::vector<aiTextureType> texture_types, bool is_srgb)
{
    for (auto&& type : texture_types) {
        aiString file;
        if (material->GetTexture(type, 0, &file) != AI_SUCCESS || file.Empty()) continue;

        if (const aiTexture* tex = scene_->GetEmbeddedTexture(file.C_Str())) {
            return load_embedded_texture(tex, type, is_srgb);
        }
        else { // load texture from file
            return load_file_texture(make_texture_path(model_base_dir_, file), type, is_srgb);
        } 
    }  

    assert(!texture_types.empty() && "Unable to return fallback texture for empty textures_types");
    spdlog::debug("For material {} there is no texture with type={}. Using fallback texture.", 
        material->GetName().C_Str(), aiTextureTypeToString(texture_types.front()));
    
    return generate_fallback_texture(texture_types.front());
}

std::shared_ptr<Texture2D> TexturesManager::load_embedded_texture(const aiTexture *texture_ptr, const aiTextureType type, bool is_srgb)
{
    auto texture_it = embedded_textures_.find(std::pair(texture_ptr, is_srgb));

    if (texture_it != embedded_textures_.end()) { // texture is already loaded, get ptr to it
        spdlog::info("Used previously loaded texture: id={}, type={}", 
            texture_it->second->id(), aiTextureTypeToString(texture_it->second->type()));
        return texture_it->second;

    } else { // new texture, load it to memory
        auto loaded_texture_ptr = std::make_shared<Texture2D>(type);
        GLsizei texture_id = loaded_texture_ptr->id();

        if (texture_ptr->mHeight == 0) {
            // load with stbimage and decode texture format
            spdlog::info("Received uncompressed texture");

            int width, height, components_number;
            uint8_t* data = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(texture_ptr->pcData), texture_ptr->mWidth, &width, &height, &components_number, 0);
            TexturesManager::gl_texture_formats formats = select_gl_formats(components_number, is_srgb);

            int levels = 1 + static_cast<int>(std::floor(std::log2(std::max(width, height))));
            glTextureStorage2D(texture_id, levels, formats.internal_format, width, height);
            glTextureSubImage2D(texture_id, 0, 0, 0, width, height, formats.format, GL_UNSIGNED_BYTE, data);
            spdlog::debug("Loaded uncompressed texture: format={}, internal_format={}", static_cast<int>(formats.format), static_cast<int>(formats.internal_format));
            stbi_image_free(data);

        } else { // raw pixel data
            int levels = 1 + static_cast<int>(std::floor(std::log2(std::max(texture_ptr->mWidth, texture_ptr->mHeight))));
            glTextureStorage2D(texture_id, levels, GL_RGBA8, texture_ptr->mWidth, texture_ptr->mHeight);
            glTextureSubImage2D(texture_id, 0, 0, 0, texture_ptr->mWidth, texture_ptr->mHeight, GL_RGBA, GL_UNSIGNED_BYTE, texture_ptr->pcData);
            spdlog::debug("Loaded uncompressed texture: format={}, internal_format={}", static_cast<int>(GL_RGBA), static_cast<int>(GL_RGBA8));
        }

        glGenerateTextureMipmap(texture_id);
        glTextureParameteri(texture_id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(texture_id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(texture_id, GL_TEXTURE_WRAP_S, (texture_ptr->achFormatHint[0] & 0x01) ? GL_REPEAT : GL_CLAMP);
        glTextureParameteri(texture_id, GL_TEXTURE_WRAP_T, (texture_ptr->achFormatHint[0] & 0x01) ? GL_REPEAT : GL_CLAMP);
    
        embedded_textures_.emplace(std::pair(texture_ptr, is_srgb), loaded_texture_ptr);
        spdlog::info("Loaded embedded texture: texture_file_path={}",  texture_ptr->mFilename.C_Str());
        return loaded_texture_ptr;
    }
}

std::shared_ptr<Texture2D> TexturesManager::load_file_texture(const std::filesystem::path file, const aiTextureType type, bool is_srgb)
{
    auto texture_it = file_textures_.find(std::pair(file, is_srgb));
    if (texture_it != file_textures_.end()) { // texture is already loaded, get ptr to it
        spdlog::info("Used previously loaded file texture: id={}, type={}", 
            texture_it->second->id(), aiTextureTypeToString(texture_it->second->type()));
        return texture_it->second;
    
    } else { // new texture, load it to memory
        int width, height, components_number;
        uint8_t *data = stbi_load(file.c_str(), &width, &height, &components_number, 0);
        if (!data) {
            spdlog::error("stb_image failed to load texture form file: texture_file_path={}. Reason: {}", file.c_str(), stbi_failure_reason());
            throw std::runtime_error("stb_image failed to load texture form file");
        }

        TexturesManager::gl_texture_formats formats = select_gl_formats(components_number, is_srgb);
        auto loaded_texture_ptr = std::make_shared<Texture2D>(type);
        GLsizei texture_id = loaded_texture_ptr->id();

        int levels = 1 + static_cast<int>(std::floor(std::log2(std::max(width, height))));
        glTextureStorage2D(texture_id, levels, formats.internal_format, width, height);
        glTextureSubImage2D(texture_id, 0, 0, 0, width, height, formats.format, GL_UNSIGNED_BYTE, data);
        stbi_image_free(data);

        glGenerateTextureMipmap(texture_id);
        glTextureParameteri(texture_id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(texture_id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(texture_id, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTextureParameteri(texture_id, GL_TEXTURE_WRAP_T, GL_REPEAT);

        file_textures_.emplace(std::pair(file, is_srgb), loaded_texture_ptr);   
        spdlog::debug("Loaded file texture: file={} format={}, internal_format={}", 
            static_cast<int>(formats.format), static_cast<int>(formats.internal_format), file.c_str());     
        return loaded_texture_ptr;
    }
}

std::shared_ptr<Texture2D> TexturesManager::generate_fallback_texture(const aiTextureType type)
{
    switch (type)
    {
    case aiTextureType::aiTextureType_BASE_COLOR:
    case aiTextureType::aiTextureType_DIFFUSE:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 255, 255, 255, 255, true)); // white

    case aiTextureType::aiTextureType_METALNESS:
    case aiTextureType::aiTextureType_DIFFUSE_ROUGHNESS:
    case aiTextureType::aiTextureType_LIGHTMAP:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 255, 255, 255, 255, true)); // white

    case aiTextureType::aiTextureType_AMBIENT_OCCLUSION:
    case aiTextureType::aiTextureType_AMBIENT:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 255, 255, 255, 255, true)); // white
        
    case aiTextureType::aiTextureType_SPECULAR:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 0, 0, 0, 255, true)); // black (no specular highlights)
        
    case aiTextureType::aiTextureType_NORMALS:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 128, 128, 255, 255, true));  // flat normal (0,0,1)
                
    case aiTextureType::aiTextureType_HEIGHT:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 128, 128, 128, 255, true));   // mid-gray (neutral height)

    case aiTextureType::aiTextureType_DISPLACEMENT:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 0, 0, 0, 255, true));

    case aiTextureType::aiTextureType_EMISSIVE:
    case aiTextureType::aiTextureType_EMISSION_COLOR:
        return std::make_shared<Texture2D>(Texture2D::create_solid_color(type, 255, 255, 255, 255, true));

    default:
        spdlog::error("Absent fallback texture for passed type={}", aiTextureTypeToString(type));
        assert(false && "Unhandled texture type fallback");
        return nullptr; 
    }
}

bool TexturesManager::starts_with(const std::string &str, const std::string &prefix)
{
    if (str.size() < prefix.size()) return false;
    return str.compare(0, prefix.size(), prefix) == 0;
}

std::filesystem::path TexturesManager::make_texture_path(const std::filesystem::path &directory, aiString const &texture_file)
{
    std::string path = texture_file.C_Str();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (starts_with(path, "./"))
        path.erase(0, 2);

    return (directory / path).lexically_normal();
}

TexturesManager::gl_texture_formats TexturesManager::select_gl_formats(int components_number, bool is_srgb)
{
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
