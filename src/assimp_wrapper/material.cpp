#include "assimp_wrapper/material.h"
#include "renderer/constants.h"

using namespace assimp_wrapper;
using namespace renderer;

assimp_wrapper::Material::Material(
    const pbr_material_properties &properties, 
    std::shared_ptr<Texture2D> albedo, 
    std::shared_ptr<Texture2D> normal, 
    std::shared_ptr<Texture2D> metallic, 
    std::shared_ptr<Texture2D> roughness, 
    std::shared_ptr<Texture2D> ao, 
    std::shared_ptr<Texture2D> emissive,
    std::shared_ptr<Texture2D> height
)
    : properties_(properties)
    , albedo_texture_(albedo)
    , normal_texture_(normal)
    , metallic_texture_(metallic)
    , roughness_texture_(roughness)
    , ao_texture_(ao)
    , emissive_texture_(emissive)
    , height_texture_(height)
{
}

float assimp_wrapper::Material::get_opacity() const
{
    return properties_.base_color.a;
}

bool assimp_wrapper::Material::is_double_sided() const
{
    return false;
}

bool assimp_wrapper::Material::is_transparent() const
{
    // explicit alpha blending (glTF alphaMode == "BLEND")
    if (properties_.alpha_mode == AlphaMode::BLEND) {
        return true;
    }

    // physical light transmission (KHR_materials_transmission, e.g., glass/water)
    if (properties_.transmission_factor > 0.0f || properties_.has_transmission_tex) {
        return true;
    }

    // legacy / non-glTF formats (OBJ, FBX) that omit alphaMode and rely on opacity < 1.0
    if (properties_.base_color.a < OPAQUE_MESH_MATERIAL_OPACITY) {
        return true;
    }

    return false;
}

void Material::bind(Shader& shader) const {

    // TODO:add material struct to shaders
    shader.set_uniform("texture_albedo", bind_texture_units::ALBEDO_TEXTURE_TEXTURE_UNIT);
    shader.set_uniform("texture_normal", bind_texture_units::NORMAL_TEXTURE_TEXTURE_UNIT);
    shader.set_uniform("texture_metallic", bind_texture_units::METALLIC_TEXTURE_TEXTURE_UNIT);
    shader.set_uniform("texture_roughness", bind_texture_units::ROUGHNESS_TEXTURE_TEXTURE_UNIT);
    shader.set_uniform("texture_ao", bind_texture_units::AO_TEXTURE_TEXTURE_UNIT);
    shader.set_uniform("texture_emissive", bind_texture_units::EMISSIVE_TEXTURE_TEXTURE_UNIT);
    shader.set_uniform("texture_height", bind_texture_units::HEIGHT_TEXTURE_TEXTURE_UNIT);

    shader.set_uniform("material.base_color", properties_.base_color);
    shader.set_uniform("material.emissive_color", properties_.emissive_color);
    shader.set_uniform("material.metallic_factor", properties_.metallic_factor);
    shader.set_uniform("material.roughness_factor", properties_.roughness_factor);
    shader.set_uniform("material.ao_strength", properties_.ao_strength);
    shader.set_uniform("material.alpha_cutoff", properties_.alpha_cutoff);
    shader.set_uniform("material.alpha_mask", properties_.alpha_mask);
    shader.set_uniform("material.is_transparent", properties_.is_transparent);
    shader.set_uniform("material.transmission_factor", properties_.transmission_factor);

    if (albedo_texture_) glBindTextureUnit(bind_texture_units::ALBEDO_TEXTURE_TEXTURE_UNIT, albedo_texture_->id());
    if (normal_texture_) glBindTextureUnit(bind_texture_units::NORMAL_TEXTURE_TEXTURE_UNIT, normal_texture_->id());
    if (metallic_texture_) glBindTextureUnit(bind_texture_units::METALLIC_TEXTURE_TEXTURE_UNIT, metallic_texture_->id());
    if (roughness_texture_) glBindTextureUnit(bind_texture_units::ROUGHNESS_TEXTURE_TEXTURE_UNIT, roughness_texture_->id());
    if (ao_texture_) glBindTextureUnit(bind_texture_units::AO_TEXTURE_TEXTURE_UNIT, ao_texture_->id());
    if (emissive_texture_) glBindTextureUnit(bind_texture_units::EMISSIVE_TEXTURE_TEXTURE_UNIT, emissive_texture_->id());
    if (height_texture_) glBindTextureUnit(bind_texture_units::HEIGHT_TEXTURE_TEXTURE_UNIT, height_texture_->id());
}






