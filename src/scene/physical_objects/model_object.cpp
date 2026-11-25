#include "scene/physical_objects/model_object.h"

using namespace scene::physical_objects;

ModelObject::ModelObject(
    AssetsStorage::shared_asset_ptr loaded_model, 
    const std::string& object_name, 
    const std::shared_ptr<Shader>& g_path_shader,
    const std::shared_ptr<Shader>& shader
)
    : ModelObject(loaded_model, object_name, std::nullopt, g_path_shader, shader)
{ }

ModelObject::ModelObject(
    AssetsStorage::shared_asset_ptr loaded_model, 
    const std::string &object_name, 
    std::optional<glm::vec3> color, 
    const std::shared_ptr<Shader> &g_path_shader, 
    const std::shared_ptr<Shader> &shader
)
    : PhysicalObject()
    , model_(std::move(loaded_model))
    , g_path_shader_(g_path_shader)
    , shader_(shader)
    , name_(object_name)
    , color_override_(color)
{ }

uint32_t ModelObject::get_vertices_count() const
{
    return model_->vertices_count;
}

uint32_t ModelObject::get_faces_count() const
{
    return model_->faces_count;
}

void ModelObject::set_shader(const std::shared_ptr<Shader> &shader)
{
    shader_ = shader;
}

std::shared_ptr<Shader> ModelObject::get_shader() const
{
    return shader_;
}

std::shared_ptr<Shader> ModelObject::get_geometry_path_shader() const
{
    return g_path_shader_;
}

std::string ModelObject::get_name() const
{
    return name_;
}

void ModelObject::render(GLenum draw_mode, bool render_transparent, const std::shared_ptr<Shader> &specific_shader) const
{
    const std::shared_ptr<Shader>& sh = specific_shader == nullptr ? shader_ : specific_shader;
    glm::mat4 base_model_mat = model_matrix();
    const auto& nodes = render_transparent ? model_->transparent_nodes : model_->opaque_nodes;

    if (color_override_.has_value()) sh->set_uniform("u_light_object_color", *color_override_);
    
    for (auto& node : nodes) {
        glm::mat4 model_mat = model_->transform_matrices[node.transform_mat_idx] * base_model_mat;
        sh->set_uniform("u_model_mat", model_mat);
        sh->set_uniform("u_normal_mat", normal_matrix(base_model_mat));

        assimp_wrapper::Material mat = model_->materials[node.material_idx];
        mat.bind(*sh);

        if (mat.is_double_sided()) {
            glEnable(GL_CULL_FACE);
            model_->meshes[node.mesh_idx].render(draw_mode); 
            glDisable(GL_CULL_FACE);
        } else {
            model_->meshes[node.mesh_idx].render(draw_mode); 
        }
        
    }
}

void ModelObject::render_geometry_path(GLenum draw_mode) const
{
    render(draw_mode, false, g_path_shader_);
}

assimp_wrapper::ModelType ModelObject::model_type() const
{
    return model_->type;
}

void ModelObject::set_color_override(std::optional<glm::vec3> color)
{
    color_override_ = color;
}
