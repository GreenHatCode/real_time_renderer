#include "ui_window/ui_window.h"
#include "misc/cpp/imgui_stdlib.h"
#include "glm/gtx/quaternion.hpp"
#include "assimp_wrapper/mesh.h"
#include "renderer/renderer.h"
#include "assimp_wrapper/model_loader.h"
#include "renderer/constants.h"

UIWindow::UIWindow(const std::shared_ptr<scene::Scene> &scene, const std::shared_ptr<scene::AssetsStorage>& assets_storage)
    : scene_(scene)
    , assets_storage_(assets_storage)
    , model_dialog_state_{.model_file_path="", .shader_name="", .name="", .flip_normals=false}
    , shader_dialog_state_{.vert_shader_file_path="", .frag_shader_file_path="", .geom_shader_file_path="", .name=""}
    , light_dialog_state_{.light_name="", .type=static_cast<int32_t>(scene::lights::LightType::DIRECTIONAL_LIGHT)}
    , model_inspector_state_{.selected_model_ptr=nullptr}
    , light_inspector_state_{.selected_light_ptr=nullptr}
    , gpu_time_to_display_(0.0)
    , cpu_time_to_display_(0.0)
    , clear_color_(0.2f, 0.1f, 0.1f, 1.0f)
    , delta_time_(0.0)
    , selected_post_processing_type_(static_cast<int32_t>(renderer::post_processing::PostProcessingTypes::NO_POST_PROCESSING))
    , selected_geometry_processing_type_(static_cast<int32_t>(renderer::GeometryProcessingTypes::NO_GEOMETRY_PROCESSING))
    , render_axes_(false)
    , render_xz_grid_(false)
    , render_xz_surface_(false)
    , gamma_(2.2f)
    , total_vertices_count_(0)
    , total_faces_count_(0)
{

}

void UIWindow::render_window()
{
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_FirstUseEver);

    // rendering options
    ImGui::Text("Read-Timer Renderer");
    ImGui::ColorEdit4("Clear color", glm::value_ptr(clear_color_));
    ImGui::Combo("Post processing", &selected_post_processing_type_, renderer::post_processing::post_processing_types_names(), static_cast<int>(renderer::post_processing::PostProcessingTypes::COUNT));    
    ImGui::Combo("Geometry processing", &selected_geometry_processing_type_, renderer::geometry_processing_types_names(), static_cast<int>(renderer::GeometryProcessingTypes::COUNT));    
    ImGui::Separator();


    ImGui::Checkbox("Render axes", &render_axes_);
    ImGui::Checkbox("Render XZ grid", &render_xz_grid_);
    ImGui::Checkbox("Render XZ surface", &render_xz_surface_);

    renderer::post_processing::PostProcessingTypes type = static_cast<renderer::post_processing::PostProcessingTypes>(selected_post_processing_type_);
    if (type == renderer::post_processing::PostProcessingTypes::GAMMA_CORRECTION
        || type == renderer::post_processing::PostProcessingTypes::HDR_POST_PROCESSING) {
        ImGui::SliderFloat("Gamma", &gamma_, renderer::post_processing::MIN_GAMMA, renderer::post_processing::MAX_GAMMA);
    }


    ImGui::Separator();
    if (ImGui::Button("manage model")) {
        ImGui::OpenPopup("manage model");
    }
    render_model_dialog();
    ImGui::SameLine();
    
    if (ImGui::Button("manage shader")) {
        ImGui::OpenPopup("manage shader");
    }
    render_shader_dialog();
    ImGui::SameLine();

    if (ImGui::Button("manage light")) {
        ImGui::OpenPopup("manage light");
    }
    render_light_dialog();
    ImGui::Separator();

    render_model_inspector();
    ImGui::Separator();

    render_lights_inspector();
    ImGui::Separator();

    // rendering statistics
    ImGui::Text("App average FPS: %.2f", calculate_fps());
    ImGui::Text("App frame time: %.2f", delta_time_);
    ImGui::Text("Total vertices count: %d", total_vertices_count_);
    ImGui::Text("Total faces count: %d", total_faces_count_);
    ImGui::Text("GPU time: %.2f", gpu_time_to_display_);
    ImGui::Text("CPU time: %.2f", cpu_time_to_display_);
}

glm::vec4 UIWindow::get_clear_color() const
{
    return clear_color_;
}

renderer::post_processing::PostProcessingTypes UIWindow::get_post_processing_type() const
{
    return static_cast<renderer::post_processing::PostProcessingTypes>(selected_post_processing_type_);
}

renderer::GeometryProcessingTypes UIWindow::get_geometry_processing_type() const
{
    return static_cast<renderer::GeometryProcessingTypes>(selected_geometry_processing_type_);
}

float UIWindow::get_delta_time() const
{
    return static_cast<float>(delta_time_);
}

uint8_t UIWindow::get_selected_internal_objects_id_mask() const
{
    uint8_t mask = 0;

    if (render_axes_) mask |= renderer::defaults::AXES_LINES_ID;
    if (render_xz_grid_) mask |= renderer::defaults::XZ_FACE_GRID_ID;
    if (render_xz_surface_) mask |= renderer::defaults::XZ_FACE_SOLID_ID;

    return mask;
}

void UIWindow::set_gpu_time_to_display(double value)
{
    gpu_time_to_display_ = value;
}

void UIWindow::set_cpu_time_to_display(double value)
{
    cpu_time_to_display_ = value;
}

float UIWindow::get_gamma() const
{
    return gamma_;
}

double UIWindow::calculate_fps()
{
    double curr_s = glfwGetTime();
    delta_time_ = curr_s - prev_s_;
    prev_s_ = curr_s;

    title_countdown_s_ -= delta_time_;
    if (title_countdown_s_ <= 0.0 && delta_time_ > 0.0) {
        fps_ = 1.0 / delta_time_;
        title_countdown_s_ = 0.1;
        return fps_;
    }
    return fps_;
}

void UIWindow::render_model_dialog()
{
    if (ImGui::BeginPopupModal("manage model", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Manage model on the scene");
        ImGui::Separator();
        ImGui::InputText("File", &model_dialog_state_.model_file_path);
        ImGui::InputText("Shader name", &model_dialog_state_.shader_name);
        ImGui::InputText("Object name", &model_dialog_state_.name);
        ImGui::Separator();

        ImGui::Checkbox("Flip normals", &model_dialog_state_.flip_normals);
        ImGui::Spacing();

        if (ImGui::Button("Load"))
        {
            uint32_t additional = 0;
            if (model_dialog_state_.flip_normals) additional |= aiProcess_FlipUVs;

            load_model(model_dialog_state_.shader_name, model_dialog_state_.name, model_dialog_state_.model_file_path, additional);
            model_dialog_state_ = {};
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();

        if (ImGui::Button("Delete")) {

            total_vertices_count_ -= model_inspector_state_.selected_model_ptr->get_vertices_count();
            total_faces_count_ -= model_inspector_state_.selected_model_ptr->get_faces_count();
            model_inspector_state_.selected_model_ptr = nullptr;
            scene_->delete_scene_object(model_dialog_state_.name);
        }
        ImGui::SameLine();     

        if (ImGui::Button("Exit"))
        {
            model_dialog_state_ = {};
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

}

void UIWindow::render_shader_dialog()
{
    if (ImGui::BeginPopupModal("manage shader", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Manage shader");
        ImGui::Separator();
        ImGui::InputText("Vertex shader", &shader_dialog_state_.vert_shader_file_path);
        ImGui::InputText("Fragmet shader", &shader_dialog_state_.frag_shader_file_path);
        ImGui::InputText("Geometry shader (optional)", &shader_dialog_state_.geom_shader_file_path);
        ImGui::InputText("Shader name", &shader_dialog_state_.name);
        ImGui::Spacing();

        if (ImGui::Button("Load")) {
            load_shader(shader_dialog_state_.name, shader_dialog_state_.vert_shader_file_path, shader_dialog_state_.frag_shader_file_path, shader_dialog_state_.geom_shader_file_path);
            shader_dialog_state_ = {};
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Delete")) {
            scene_->delete_shader(shader_dialog_state_.name);
        }

        ImGui::SameLine();

        if (ImGui::Button("Exit")) {
            shader_dialog_state_ = {};
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

void UIWindow::render_light_dialog()
{
    if (ImGui::BeginPopupModal("manage light", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Manage light");
        ImGui::Separator();
        ImGui::InputText("Name", &light_dialog_state_.light_name);

        ImGui::Combo("Light type", &light_dialog_state_.type, scene::lights::get_light_type_names(), static_cast<int>(scene::lights::LightType::COUNT));

        if (ImGui::Button("Add")) {
            add_light(light_dialog_state_.light_name, static_cast<scene::lights::LightType>(light_dialog_state_.type));
            light_dialog_state_ = {};
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Delete")) {
            std::shared_ptr<scene::lights::LightBase> light = scene_->get_light(light_dialog_state_.light_name);
            
            switch(light->get_type())
            {
            case scene::lights::LightType::DIRECTIONAL_LIGHT: break;
            case scene::lights::LightType::POINT_LIGHT:
            {
                scene::lights::PointLight& light_ref = static_cast<scene::lights::PointLight&>(*light);

                total_vertices_count_ -= light_ref.get_model_ptr()->get_vertices_count();
                total_faces_count_ -= light_ref.get_model_ptr()->get_faces_count();

                scene_->delete_scene_object(light_ref.get_model_ptr()->get_name());
            }
                break;
            case scene::lights::LightType::SPOT_LIGHT:
            {
                scene::lights::SpotLight& light_ref = static_cast<scene::lights::SpotLight&>(*light);

                total_vertices_count_ -= light_ref.get_model_ptr()->get_vertices_count();
                total_faces_count_ -= light_ref.get_model_ptr()->get_faces_count();

                scene_->delete_scene_object(light_ref.get_model_ptr()->get_name());
            }
                break;

            default:
                spdlog::error("Unknow light type to delete light's model, light_name={} type={}", light->get_name(), static_cast<int>(light->get_type()));
                assert(false);
                break;
            }
            
            scene_->delete_scene_object(light_dialog_state_.light_name);
        }

        ImGui::SameLine();

        if (ImGui::Button("Exit")) {
            light_dialog_state_ = {};
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

void UIWindow::render_model_inspector()
{
    // list box of loaded models
    ImVec2 list_box_size = ImGui::GetWindowSize();
    list_box_size.y = 60;
    ImGui::Text("Shaders List");
    if (ImGui::BeginListBox("##ShadersList", list_box_size))
    {
        for (const auto& s : scene_->get_shaders()) {
            bool selected = false;
            ImGui::Selectable(s->get_name().c_str(), selected);
        }
        ImGui::EndListBox();
    }

    ImGui::Text("Models List");
    if (ImGui::BeginListBox("##ModelsList", list_box_size))
    {
        for (const auto& m : scene_->get_model_objects()) {
            bool selected = model_inspector_state_.selected_model_ptr == m;

            if (ImGui::Selectable(m->get_name().c_str(), selected)) {
                if (selected) {
                    set_model_selected(model_inspector_state_.selected_model_ptr, false);
                    model_inspector_state_.selected_model_ptr = nullptr;
                } else {
                    set_model_selected(model_inspector_state_.selected_model_ptr, false);
                    model_inspector_state_.selected_model_ptr = m;
                    set_model_selected(model_inspector_state_.selected_model_ptr, true);
                }
            }

            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndListBox();
    }

    if (model_inspector_state_.selected_model_ptr)
    {
        ImGui::Separator();
        ImGui::Text("Selected Object");

        glm::vec3 pos = model_inspector_state_.selected_model_ptr->get_move_vector();
        if (ImGui::DragFloat3("Position", glm::value_ptr(pos), 0.05f))
            model_inspector_state_.selected_model_ptr->move(pos);

        glm::vec3 angles = glm::degrees(glm::eulerAngles(model_inspector_state_.selected_model_ptr->get_rotation()));
        if (ImGui::DragFloat3("Rotation angle (degrees)", glm::value_ptr(angles), 0.01f))
            model_inspector_state_.selected_model_ptr->set_rotation(glm::quat(glm::radians(angles)));

        glm::vec3 scale = model_inspector_state_.selected_model_ptr->get_scaling_vector();
        if (ImGui::DragFloat3("Scale", glm::value_ptr(scale), 0.01f))
            model_inspector_state_.selected_model_ptr->scale(scale);
   
        auto shader_ptr = model_inspector_state_.selected_model_ptr->get_shader();
        if (ImGui::BeginCombo("Shader", shader_ptr->get_name().c_str()))
        {
            for (const auto& shader : scene_->get_shaders())
            {
                bool selected = shader == shader_ptr;

                if (ImGui::Selectable(shader->get_name().c_str(), selected))
                    model_inspector_state_.selected_model_ptr->set_shader(shader);

                if (selected)
                    ImGui::SetItemDefaultFocus();
            }

            ImGui::EndCombo();
        }
    
    }
}

void UIWindow::render_lights_inspector()
{
    ImVec2 list_box_size = ImGui::GetWindowSize();
    list_box_size.y = 60;
    ImGui::Text("LightsList");
    if (ImGui::BeginListBox("##LightsList", list_box_size))
    {
        for (const auto& m : scene_->get_lights()) {
            bool selected = (light_inspector_state_.selected_light_ptr == m);

            if (ImGui::Selectable(m->get_name().c_str(), selected)) {
                if (selected) {
                    set_light_model_selected(light_inspector_state_.selected_light_ptr, false);
                    light_inspector_state_.selected_light_ptr = nullptr;
                } else {
                    set_light_model_selected(light_inspector_state_.selected_light_ptr, false);
                    light_inspector_state_.selected_light_ptr = m;
                    set_light_model_selected(light_inspector_state_.selected_light_ptr, true);
                }
            }

            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndListBox();
    }

    if (light_inspector_state_.selected_light_ptr)
    {
        ImGui::Separator();
        ImGui::Text("Selected Light");

        switch (light_inspector_state_.selected_light_ptr->get_type())
        {
        case scene::lights::LightType::DIRECTIONAL_LIGHT:
            render_directional_light_editor(static_cast<scene::lights::DirectionalLight &>(*light_inspector_state_.selected_light_ptr));
            break;
        case scene::lights::LightType::POINT_LIGHT:
            render_point_light_editor(static_cast<scene::lights::PointLight &>(*light_inspector_state_.selected_light_ptr));
            break;
        case scene::lights::LightType::SPOT_LIGHT:
            render_spot_light_editor(static_cast<scene::lights::SpotLight &>(*light_inspector_state_.selected_light_ptr));
            break;

        default:
            spdlog::error("Unknow light type to render imgui editor, type={}", static_cast<int>(light_inspector_state_.selected_light_ptr->get_type()));
            assert(false);
            break;
        }
    }

}

void UIWindow::render_common_lights_editor(scene::lights::LightBase &light)
{
    auto ambient = light.get_ambient();
    if (ImGui::DragFloat3("Ambient", glm::value_ptr(ambient)))
        light.set_ambient(ambient);

    auto diffuse = light.get_diffuse();
    if (ImGui::DragFloat3("Diffuse", glm::value_ptr(diffuse)))
        light.set_diffuse(diffuse);

    auto specular = light.get_specular();
    if (ImGui::DragFloat3("Specular", glm::value_ptr(specular)))
        light.set_specular(specular);
}

void UIWindow::render_directional_light_editor(scene::lights::DirectionalLight &light)
{
    render_common_lights_editor(light);
    
    auto color = light.get_color();
    if (ImGui::ColorEdit3("Color", glm::value_ptr(color)))
        light.set_color(color);

    auto dir = light.get_direction();
    if (ImGui::DragFloat3("Direction", glm::value_ptr(dir), 0.05f))
        light.set_direction(dir);
}

void UIWindow::render_point_light_editor(scene::lights::PointLight &light)
{
    render_common_lights_editor(light);

    auto color = light.get_color();
    if (ImGui::ColorEdit3("Color", glm::value_ptr(color))) light.set_color(color);
        
    auto pos = light.get_position();
    if (ImGui::DragFloat3("Position", glm::value_ptr(pos), 0.05f)) light.set_position(pos);

    auto linear = light.get_linear();
    if (ImGui::SliderFloat("Linear", &linear, scene::lights::lighting_constants::MIN_LIGHT_LINEAR, scene::lights::lighting_constants::MAX_LIGHT_LINEAR))
        light.set_linear(linear);

    auto quadratic = light.get_quadratic();
    if (ImGui::SliderFloat("Quadratic", &quadratic, scene::lights::lighting_constants::MIN_LIGHT_QUADRATIC, scene::lights::lighting_constants::MAX_LIGHT_QUADRATIC))
        light.set_quadratic(quadratic);
}

void UIWindow::render_spot_light_editor(scene::lights::SpotLight &light)
{
    render_common_lights_editor(light);

    auto color = light.get_color();
    if (ImGui::ColorEdit3("Color", glm::value_ptr(color))) light.set_color(color);
        
    auto pos = light.get_position();
    if (ImGui::DragFloat3("Position", glm::value_ptr(pos), 0.05f)) light.set_position(pos);

    auto dir = light.get_direction();
    if (ImGui::DragFloat3("Direction", glm::value_ptr(dir), 0.05f)) light.set_direction(dir);

    auto linear = light.get_linear();
    if (ImGui::SliderFloat("Linear", &linear, scene::lights::lighting_constants::MIN_LIGHT_LINEAR, scene::lights::lighting_constants::MAX_LIGHT_LINEAR))
        light.set_linear(linear);

    auto quadratic = light.get_quadratic();
    if (ImGui::SliderFloat("Quadratic", &quadratic, scene::lights::lighting_constants::MIN_LIGHT_QUADRATIC, scene::lights::lighting_constants::MAX_LIGHT_QUADRATIC))
        light.set_quadratic(quadratic);

    auto cut_off = light.get_cut_off();
    if (ImGui::SliderFloat("Cut off angle (degrees)", &cut_off, scene::lights::lighting_constants::MIN_SPOT_CUTOFF, light.get_outer_cut_off()))
        light.set_cut_off(cut_off);

    auto outer_cut_off = light.get_outer_cut_off();
    if (ImGui::SliderFloat("Outer cut off angle (degrees)", &outer_cut_off, light.get_cut_off(), scene::lights::lighting_constants::MAX_SPOT_CUTOFF))
        light.set_outer_cut_off(outer_cut_off);
}

void UIWindow::set_model_selected(const std::shared_ptr<scene::physical_objects::PhysicalObject>& model_ptr, bool selected)
{
    if (model_ptr == nullptr) {
        spdlog::debug("Attemp to select model by nullptr, selected: {}", selected ? "true" : "false");
        return;
    }

    model_ptr->set_selected(selected);
}

void UIWindow::set_light_model_selected(const std::shared_ptr<scene::lights::LightBase> &light_ptr, bool selected)
{
    if (light_ptr == nullptr) {
        spdlog::debug("Attemp to select light model by nullptr, selected: {}", selected ? "true" : "false");
        return;
    }

    switch (light_ptr->get_type())
    {
    case scene::lights::LightType::DIRECTIONAL_LIGHT: // no model, skip
        break;
    case scene::lights::LightType::POINT_LIGHT:
        {
            scene::lights::PointLight light = static_cast<scene::lights::PointLight &>(*light_ptr);
            if (auto model_ptr = light.get_model_ptr()) {
                model_ptr->set_selected(selected);
                spdlog::debug("Selected model {} to {}", model_ptr->get_name(), selected ? "true" : "false");
            }
            else
            {
                spdlog::warn("Failed to select point light model. Light name={}", light.get_name().c_str());
            }
        }
        break;
    case scene::lights::LightType::SPOT_LIGHT:
        {
            scene::lights::SpotLight light = static_cast<scene::lights::SpotLight &>(*light_ptr);
            if (auto model_ptr = light.get_model_ptr()) {
                model_ptr->set_selected(selected);
                spdlog::debug("Selected model {} to {}", model_ptr->get_name(), selected ? "true" : "false");
            }
            else
            {
                spdlog::warn("Failed to select spot light model. Light name={}", light.get_name().c_str());
            }
        }
        break;

    default:
        spdlog::error("Unknow light type to select model, type={}", static_cast<int>(light_ptr->get_type()));
        assert(false);
        break;
    }
}

void UIWindow::load_model(const std::string &shader_name, const std::string &name, const std::filesystem::path &file_path, uint32_t additional_post_processing_flags, const glm::vec3& scale_vec)
{
    std::shared_ptr<Shader> model_shader = scene_->get_shader(shader_name);
    if (model_shader == nullptr) {
        spdlog::error("Failed to load model {}. There isn't shader with name={}", file_path.c_str(), shader_name.c_str());
        return;
    }

    try {
        assimp_wrapper::ModelLoader loader;
        scene::AssetsStorage::shared_model_ptr asset_ptr = assets_storage_->get_model(file_path); 
        if (asset_ptr == nullptr) {    
            assimp_wrapper::model_t model = loader.load_model(
                file_path, 
                assimp_wrapper::POST_PROCESSING_FLAGS | additional_post_processing_flags);

            asset_ptr = assets_storage_->push_model(
                file_path, 
                std::move(model));
        }

        std::shared_ptr<Shader> g_shader = scene_->get_internal_shader(
            loader.has_height_map() ? scene::InternalShadersIDS::GEOMETRY_PATH_WITH_HEIGHT_MAP_SHADER : scene::InternalShadersIDS::GEOMETRY_PATH_SHADER);
        
        std::shared_ptr<scene::physical_objects::ModelObject> loaded_model = std::make_shared<scene::physical_objects::ModelObject>(
            asset_ptr,
            name,
            g_shader,
            model_shader
        );

        loaded_model->scale(scale_vec);
        scene_->add_object(loaded_model);

        total_vertices_count_ += loaded_model->get_vertices_count();
        total_faces_count_ += loaded_model->get_faces_count();

    } catch (const std::exception &e) {
        spdlog::error("Caught exception during loading model {}, what: {}", file_path.c_str(), e.what());
    }
}

void UIWindow::load_shader(const std::string &name, const std::filesystem::path &vertex_shader_file, const std::filesystem::path &fragment_shader_file, const std::filesystem::path &geometry_shader_file)
{
    try {
        std::shared_ptr<Shader> shader = std::make_shared<Shader>(name, vertex_shader_file.c_str(), fragment_shader_file.c_str(), geometry_shader_file.c_str());
        scene_->add_shader(shader);

    } catch (const std::exception& e) {
        spdlog::error("Failed to load shader: {}", e.what());
    }
    
}

void UIWindow::add_light(const std::string &name, scene::lights::LightType type, glm::vec3 direction, glm::vec3 position)
{
    switch (type)
    {
    case scene::lights::LightType::DIRECTIONAL_LIGHT:
        try {
            std::shared_ptr<scene::lights::DirectionalLight> dl = std::make_shared<scene::lights::DirectionalLight>(name);
            dl->set_direction(direction); // todo: remove on release
            scene_->add_light(dl);

        } catch (const std::exception& e) {
            spdlog::error("Failed to add DirectionalLight: {}", e.what());
        }
        break;
    case scene::lights::LightType::POINT_LIGHT:
        try {
            std::shared_ptr<Shader> model_shader = scene_->get_shader(std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_SHADER_NAME));
            if (model_shader == nullptr) {
                spdlog::error("Failed to load point light model {}. Required shader with name={}", 
                    scene::physical_objects::physical_light_object_constants::LIGHT_SPHERE_MODEL_FILE.data(), 
                    scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_SHADER_NAME.data());
                return;
            }

            assimp_wrapper::ModelLoader loader;
            scene::AssetsStorage::shared_model_ptr asset_ptr = assets_storage_->get_model(scene::physical_objects::physical_light_object_constants::LIGHT_SPHERE_MODEL_FILE.data()); 
            if (asset_ptr == nullptr) {    
                assimp_wrapper::model_t model = loader.load_model(
                    scene::physical_objects::physical_light_object_constants::LIGHT_SPHERE_MODEL_FILE, 
                    assimp_wrapper::LIGHT_MODEL_POSTPROCESSING_FLAGS);

                asset_ptr = assets_storage_->push_model(
                    scene::physical_objects::physical_light_object_constants::LIGHT_SPHERE_MODEL_FILE.data(), 
                    std::move(model));

            }

            std::shared_ptr<Shader> g_shader = scene_->get_internal_shader(
                loader.has_height_map() ? scene::InternalShadersIDS::GEOMETRY_PATH_WITH_HEIGHT_MAP_SHADER : scene::InternalShadersIDS::GEOMETRY_PATH_SHADER);
        
            // TODO: despite on the same asset, ptr is unique per light obj, consider switching to unique_ptr
            std::shared_ptr<scene::physical_objects::ModelObject> light_model = 
                std::make_shared<scene::physical_objects::ModelObject>(
                    asset_ptr,
                    name + std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_NAME_SUFFIX),
                    glm::vec3(1.0f),
                    g_shader,
                    model_shader);

            std::shared_ptr<scene::lights::PointLight> pl = std::make_shared<scene::lights::PointLight>(name, light_model, position);
            
            scene_->add_light(pl);
            total_vertices_count_ += light_model->get_vertices_count();
            total_faces_count_ += light_model->get_faces_count();

        } catch (const std::exception& e) {
            spdlog::error("Failed to add PointLight: {}", e.what());
        }
        break;
    case scene::lights::LightType::SPOT_LIGHT:
        try {
            std::shared_ptr<Shader> model_shader = scene_->get_shader(std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_SHADER_NAME));
            if (model_shader == nullptr) {
                spdlog::error("Failed to load spot light model {}. Required shader with name={}", 
                    scene::physical_objects::physical_light_object_constants::LIGHT_CONE_MODEL_FILE.data(), 
                    scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_SHADER_NAME.data());
                return;
            }

            assimp_wrapper::ModelLoader loader;
            scene::AssetsStorage::shared_model_ptr asset_ptr = assets_storage_->get_model(scene::physical_objects::physical_light_object_constants::LIGHT_CONE_MODEL_FILE.data()); 
            if (asset_ptr == nullptr) {    
                assimp_wrapper::model_t model = loader.load_model(
                    scene::physical_objects::physical_light_object_constants::LIGHT_CONE_MODEL_FILE, 
                    assimp_wrapper::LIGHT_MODEL_POSTPROCESSING_FLAGS);

                asset_ptr = assets_storage_->push_model(
                    scene::physical_objects::physical_light_object_constants::LIGHT_CONE_MODEL_FILE.data(), 
                    std::move(model));
            }

            std::shared_ptr<Shader> g_shader = scene_->get_internal_shader(
                loader.has_height_map() ? scene::InternalShadersIDS::GEOMETRY_PATH_WITH_HEIGHT_MAP_SHADER : scene::InternalShadersIDS::GEOMETRY_PATH_SHADER);
        
            // TODO: despite on the same asset, ptr is unique per light obj, consider switching to unique_ptr
            std::shared_ptr<scene::physical_objects::ModelObject> light_model =
                std::make_shared<scene::physical_objects::ModelObject>(
                    asset_ptr,
                    name + std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_NAME_SUFFIX),
                    glm::vec3(1.0f),
                    g_shader,
                    model_shader);

            std::shared_ptr<scene::lights::SpotLight> spl = std::make_shared<scene::lights::SpotLight>(name, light_model, position, direction);
            
            
            
            spl->set_direction(direction); // todo: remove on release
            spl->set_position(position); // todo: remove on release
            
            light_model->scale(glm::vec3(0.15f));
            
            scene_->add_light(spl);
            total_vertices_count_ += light_model->get_vertices_count();
            total_faces_count_ += light_model->get_faces_count();

        } catch (const std::exception& e) {
            spdlog::error("Failed to add PointLight: {}", e.what());
        }
        break;
        
    default:
        spdlog::error("Can't add light to scene, unknow light type: {}", static_cast<int>(type));
        assert(false);
        break;
    }
}
