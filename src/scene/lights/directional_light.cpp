#include "scene/lights/directional_light.h"
#include "renderer/renderer.h"
#include "renderer/constants.h"

using namespace scene::lights;
using namespace scene::lights::lighting_constants;

DirectionalLight::DirectionalLight(
    const std::string& name, 
    glm::vec3 ambient, 
    glm::vec3 diffuse, 
    glm::vec3 specular, 
    glm::vec3 rgb_color, 
    glm::vec3 direction
)
    : LightBase(ambient, diffuse, specular)
    , direction_(glm::normalize(direction))
    , name_(name)
    , type_(LightType::DIRECTIONAL_LIGHT)
    , color_rgb_(glm::clamp(rgb_color, MIN_LIGHTING_COLOR_VALUE, MAX_LIGHTING_COLOR_VALUE))
{

    ortho_mat_ = glm::ortho(
        -lighting_constants::LIGHTS_ORTHO_SIDE_SIZE, 
        lighting_constants::LIGHTS_ORTHO_SIDE_SIZE, 
        -lighting_constants::LIGHTS_ORTHO_SIDE_SIZE, 
        lighting_constants::LIGHTS_ORTHO_SIDE_SIZE,
        lighting_constants::CAMERA_DEFAULT_NEAR_PLANE, 
        lighting_constants::DIRECTIONAL_LIGHT_DEFAULT_FAR_PLANE
    );
}

void DirectionalLight::set_color(glm::vec3 rgb_color)
{
    color_rgb_ = glm::clamp(rgb_color, MIN_LIGHTING_COLOR_VALUE, MAX_LIGHTING_COLOR_VALUE);
}

glm::vec3 DirectionalLight::get_color() const
{
    return color_rgb_;
}

void DirectionalLight::set_direction(glm::vec3 direction)
{
    direction_ = glm::normalize(direction);
}

glm::vec3 DirectionalLight::get_direction() const
{
    return direction_;
}

size_t DirectionalLight::get_view_count() const
{
    return VIEW_COUNT;
}

glm::mat4 DirectionalLight::view_matrix(size_t face_idx) const
{
    glm::vec3 position = -direction_ * DISTANCE_FROM_DIRECTION_PRESCALER;

    if (glm::abs(glm::dot(renderer::defaults::WORLD_UP, direction_)) > 0.999f) {
        // the dir and world_up vectors are collinear, fallback
        return glm::lookAt(position, LOOK_POINT, renderer::defaults::FALLBACK_WORLD_UP);
    }    
    
    return glm::lookAt(position, LOOK_POINT, renderer::defaults::WORLD_UP);
}

glm::mat4 DirectionalLight::projection_matrix(float framebuffer_width, float framebuffer_height) const
{
    return ortho_mat_;
}

std::string DirectionalLight::get_name() const
{
    return name_;
}

LightType DirectionalLight::get_type() const
{
    return type_;
}

void DirectionalLight::upload_components(Shader& obj_shader, size_t light_idx) const
{
    std::string uniform_name = "directional_lights[" + std::to_string(light_idx) + "]";
    obj_shader.set_uniform(uniform_name + ".ambient", get_ambient());
    obj_shader.set_uniform(uniform_name + ".diffuse", get_diffuse());
    obj_shader.set_uniform(uniform_name + ".specular", get_specular());
    obj_shader.set_uniform(uniform_name + ".color", get_color());
    obj_shader.set_uniform(uniform_name + ".direction", direction_);
    obj_shader.set_uniform(uniform_name + ".light_space_mat", ortho_mat_ * view_matrix());
}

std::shared_ptr<scene::physical_objects::ModelObject> DirectionalLight::get_model_ptr() const
{
    return nullptr;
}
