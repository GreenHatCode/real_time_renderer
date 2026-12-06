#include "renderer/renderer.h"
#include "glm/gtx/norm.hpp"
#include "scene/lights/spot_light.h"
#include "renderer/frame_buffers/shadow_cubemap_frame_buffer.h"
#include "renderer/frame_buffers/shadow_frame_buffer.h"
#include "assimp_wrapper/model.h"
#include "renderer/constants.h"
#include "spdlog/spdlog.h"

using namespace renderer;

Renderer::Renderer(std::shared_ptr<const scene::Scene> scene)
    : config_()
    , scene_(scene)
    , curr_shader_ptr_(nullptr)
    , ssao_processor_()
    , post_processor_()
    , geometry_processor_()
    , g_buffer_(1, 1)
    , hdr_framebuffer_(framebuffers::FrameBuffer::create_hdr())
    , ubo_manager()
    , framebuffer_width_(0)
    , framebuffer_height_(0)
{

    shadow_frame_buffers_.emplace(
        scene::lights::LightType::DIRECTIONAL_LIGHT, 
        std::make_unique<framebuffers::ShadowFrameBuffer>(framebuffers::ShadowFrameBuffer(framebuffers::DEFAULT_SHADOW_MAP_WIDTH, framebuffers::DEFAULT_SHADOW_MAP_HEIGHT))
    );

    shadow_frame_buffers_.emplace(
        scene::lights::LightType::SPOT_LIGHT, 
        std::make_unique<framebuffers::ShadowFrameBuffer>(framebuffers::ShadowFrameBuffer(framebuffers::DEFAULT_SHADOW_MAP_WIDTH, framebuffers::DEFAULT_SHADOW_MAP_HEIGHT))
    );

    shadow_frame_buffers_.emplace(
        scene::lights::LightType::POINT_LIGHT, 
        std::make_unique<framebuffers::ShadowCubemapFrameBuffer>(framebuffers::ShadowCubemapFrameBuffer(framebuffers::DEFAULT_SHADOW_MAP_WIDTH, framebuffers::DEFAULT_SHADOW_MAP_HEIGHT))
    );





    // OpenGL configuration
    glEnable(GL_DEPTH_TEST);

    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glStencilMask(0x00);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::bind_global_textures()
{
    glBindTextureUnit(bind_texture_units::DIRECTIONAL_LIGHTS_SHADOW_MAP_TEXTURE_UNIT, 
        shadow_frame_buffers_.at(scene::lights::LightType::DIRECTIONAL_LIGHT)->get_depth_map());
    glBindTextureUnit(bind_texture_units::SPOT_LIGHTS_SHADOW_MAP_TEXTURE_UNIT, 
        shadow_frame_buffers_.at(scene::lights::LightType::SPOT_LIGHT)->get_depth_map());
    glBindTextureUnit(bind_texture_units::POINT_LIGHTS_SHADOW_MAP_TEXTURE_UNIT, 
        shadow_frame_buffers_.at(scene::lights::LightType::POINT_LIGHT)->get_depth_map());

    glBindTextureUnit(bind_texture_units::FRAG_COORDS_TEXTURE_UNIT, g_buffer_.get_position_buffer_texture());
    glBindTextureUnit(bind_texture_units::FRAG_NORMAL_TEXTURE_UNIT, g_buffer_.get_normal_buffer_texture());
    glBindTextureUnit(bind_texture_units::FRAG_COLOR_TEXTURE_UNIT, g_buffer_.get_albedospec_buffer_texture());
    glBindTextureUnit(bind_texture_units::FRAG_ORM_TEXTURE_UNIT, g_buffer_.get_orm_buffer_texture());
    glBindTextureUnit(bind_texture_units::FRAG_EMISSIVE_TEXTURE_UNIT, g_buffer_.get_emissive_buffer_texture());
    glBindTextureUnit(bind_texture_units::DEPTH_BUFFER_TEXTURE_UNIT, g_buffer_.get_depth_map_texture());
    glBindTextureUnit(bind_texture_units::AMBIENT_OCCLUSION_TEXTURE_UNIT, ssao_processor_.get_ssao_oclusion_texture());
}

void renderer::Renderer::upload_per_frame_ubos()
{
    ShadersUBOManager::FrameUBOData frame_data;
    frame_data.camera_pos = glm::vec4(config_.camera_position.x, config_.camera_position.y, config_.camera_position.z, 1.0f);
    frame_data.projection_mat = config_.projection_mat;
    frame_data.view_mat = config_.view_mat;

    ShadersUBOManager::LightsUBOData lights_data;
    ShadersUBOManager::LightsUBOWriter writer{.data = lights_data};
    for (auto&& light: scene_lights_buffer_) {
        light->write_ubo_data(writer);   
    }
    lights_data.light_counts = glm::ivec4(writer.dir_count, writer.point_count, writer.spot_count, 0);

    ubo_manager.upload_frame_ubo_data(frame_data);
    ubo_manager.upload_lights_ubo_data(lights_data);
}

void renderer::Renderer::use_shader(const std::shared_ptr<Shader> &shader_ptr)
{
    if (shader_ptr == nullptr) {
        curr_shader_ptr_ = nullptr;
        return;
    }

    if (shader_ptr.get() != curr_shader_ptr_) {
        curr_shader_ptr_ = shader_ptr.get();
        shader_ptr->use();
    }
}

void renderer::Renderer::build_rendering_queues()
{
    opaque_objects_render_queue_.clear();
    transparent_objects_render_queue_.clear();
    forward_render_render_queue_.clear();

    // special objects
    for (const auto &obj : scene_->get_internal_objects()) {
        if (config_.internal_objects_id_mask & obj.id) {
            obj.ptr->move(glm::vec3(config_.camera_position.x, obj.ptr->get_move_vector().y, config_.camera_position.z));
            
            if (obj.id == renderer::defaults::XZ_FACE_SOLID_ID) // opaque plane where shadows can be rendered
                opaque_objects_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj.ptr, .distance_to_viewer=0.0f, .draw_mode=obj.draw_mode});
            else 
                forward_render_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj.ptr, .distance_to_viewer=0.0f, .draw_mode=obj.draw_mode});
        }
    }

    // lights models
    for (auto&& obj : scene_->get_lights()) {
        if (auto model_ptr = obj->get_model_ptr(); model_ptr != nullptr) {
            forward_render_render_queue_.emplace_back(
                RenderQueueObject{.obj_ptr=model_ptr, .distance_to_viewer=0.0f, .draw_mode=assimp_wrapper::DEFAULT_DRAW_MODE});
        }
    }

    for (const auto &obj : scene_->get_model_objects())
    {
        if (obj->is_selected()) {
            forward_render_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj, .distance_to_viewer=0.0f, .draw_mode=assimp_wrapper::DEFAULT_DRAW_MODE});
            continue;
        }

        switch (obj->model_type())
        {
        case assimp_wrapper::ModelType::OPAQUE:
            opaque_objects_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj, .distance_to_viewer=0.0f, .draw_mode=assimp_wrapper::DEFAULT_DRAW_MODE});
            break;
        case assimp_wrapper::ModelType::TRANSPARENT:
        {
            float distance = glm::length2(config_.camera_position - obj->get_move_vector());
            transparent_objects_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj, .distance_to_viewer=distance, .draw_mode=assimp_wrapper::DEFAULT_DRAW_MODE});
        }
            break;
        case assimp_wrapper::ModelType::OPAQUE_AND_TRANSPARENT:
        {
            float distance = glm::length2(config_.camera_position - obj->get_move_vector());
            transparent_objects_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj, .distance_to_viewer=distance, .draw_mode=assimp_wrapper::DEFAULT_DRAW_MODE});
            opaque_objects_render_queue_.emplace_back(RenderQueueObject{.obj_ptr=obj, .distance_to_viewer=0.0f, .draw_mode=assimp_wrapper::DEFAULT_DRAW_MODE});
        }
            break;
        
        default:
            spdlog::error("Unknown model_type passed to renderer: {}", static_cast<int>(obj->model_type()));
            assert(false);
            break;
        }
    }

    std::sort(
        transparent_objects_render_queue_.begin(), 
        transparent_objects_render_queue_.end(), 
        [](const RenderQueueObject& lhs, const RenderQueueObject& rhs) 
        { 
            return lhs.distance_to_viewer > rhs.distance_to_viewer; 
        }
    );
}

void renderer::Renderer::do_shadow_map_render()
{
    std::shared_ptr<Shader> shader = nullptr;
    
    uint32_t directional_light_idx = 0;
    uint32_t point_light_idx = 0;
    uint32_t spot_light_idx = 0;

    for (auto&& light: scene_lights_buffer_) {

        const auto type = light->get_type();
        framebuffers::IShadowFrameBuffer* fb = shadow_frame_buffers_.at(type).get();
        glViewport(0, 0, fb->get_width(), fb->get_height());

        std::shared_ptr<Shader> shader = (type == scene::lights::LightType::POINT_LIGHT)
                ? scene_->get_internal_shader(scene::InternalShadersIDS::SHADOW_MAP_POINT_LIGHT_SHADER)
                : scene_->get_internal_shader(scene::InternalShadersIDS::SHADOW_MAP_EMPTY_FRAG_SHADER);

        shader->use();


        uint32_t base_slice;
        if (type == scene::lights::LightType::DIRECTIONAL_LIGHT) base_slice = directional_light_idx++;
        else if (type == scene::lights::LightType::SPOT_LIGHT) base_slice = spot_light_idx++;
        else if (type == scene::lights::LightType::POINT_LIGHT) base_slice = point_light_idx++ * framebuffers::ShadowCubemapFrameBuffer::CUBEMAP_LAYERS_MULTIPLICATOR;
        else assert(false && "Unsupported light type");

        const size_t view_count = light->get_view_count();
        for (size_t face = 0; face < view_count; ++face) {
            fb->bind(base_slice + face);

            shader->set_uniform("u_light_space_mat", light->projection_matrix(fb->get_width(), fb->get_height()) * light->view_matrix(face));

            if (type == scene::lights::LightType::POINT_LIGHT) {
                shader->set_uniform("point_idx", point_light_idx-1);
            }

            render_shadow_depth_buffer(shader);

        }
        
        fb->unbind();
    }

    glViewport(0, 0, framebuffer_width_, framebuffer_height_);
    use_shader(nullptr);
}

void renderer::Renderer::do_geometry_path_render()
{
    // render all opaque MESHES except lights
    g_buffer_.rescale(framebuffer_width_, framebuffer_height_);
    g_buffer_.bind();

    glClearColor(config_.clear_color_rgba.r, config_.clear_color_rgba.g, config_.clear_color_rgba.b, config_.clear_color_rgba.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    render_opaque_scene_objects();

    g_buffer_.unbind();
    use_shader(nullptr);
}

void renderer::Renderer::do_ssao_path_render()
{
    ssao_processor_.do_ssao_render(g_buffer_, config_.view_mat, config_.projection_mat);
    use_shader(nullptr);
}

void renderer::Renderer::do_color_path_render()
{
    glClearColor(config_.clear_color_rgba.r, config_.clear_color_rgba.g, config_.clear_color_rgba.b, config_.clear_color_rgba.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    use_shader(scene_->get_internal_shader(scene::InternalShadersIDS::COLOR_PATH_SHADER));

    glDisable(GL_DEPTH_TEST);
    post_processing::render_zero_buffer_quad();
    glEnable(GL_DEPTH_TEST);
}

void renderer::Renderer::do_forward_path_render()
{
    // copy depth buffer from g-buffer
    GLint fbo_id;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo_id);
    g_buffer_.blit_depth_to_framebuffer(framebuffer_width_, framebuffer_height_, fbo_id);
   
    // render lights
    glEnable(GL_BLEND);
    for (auto&& obj : forward_render_render_queue_) {
        
        // if (obj.obj_ptr->is_selected()) {
        //     render_scene_object_with_outline(obj); 
        //     continue;
        // }

        use_shader(obj.obj_ptr->get_shader());
        obj.obj_ptr->render(obj.draw_mode, false);
        obj.obj_ptr->render(obj.draw_mode, true);
    }

    render_transparent_scene_objects();
    glDisable(GL_BLEND);
}

void Renderer::render_opaque_scene_objects()
{
    if (config_.geometry_processing_type == post_processing::GeometryProcessingTypes::NO_GEOMETRY_PROCESSING) {
        for (const auto& obj: opaque_objects_render_queue_) {
            use_shader(obj.obj_ptr->get_geometry_path_shader());
            obj.obj_ptr->render_geometry_path(obj.draw_mode); 
        }
    } else if (config_.geometry_processing_type == post_processing::GeometryProcessingTypes::NORMALS_VISUALIZATIONS) {
        auto processing_shader = geometry_processor_.get_geometry_shader(config_.geometry_processing_type);
        for (const auto& obj: opaque_objects_render_queue_) {
            use_shader(obj.obj_ptr->get_geometry_path_shader());
            obj.obj_ptr->render_geometry_path(obj.draw_mode); 
            use_shader(processing_shader);
            obj.obj_ptr->render(obj.draw_mode, false, processing_shader); 
        }
    } else {
        auto processing_shader = geometry_processor_.get_geometry_shader(config_.geometry_processing_type);
        use_shader(processing_shader);
        for (const auto& obj: opaque_objects_render_queue_) {
            obj.obj_ptr->render(obj.draw_mode, false, processing_shader);
        } 
    }
}

void renderer::Renderer::render_transparent_scene_objects()
{
    // render all opaque meshes first, then transparent
    // the model can contain only transparent meshes,
    // but can contain a mix of opaque and transparent
    if (config_.geometry_processing_type == post_processing::GeometryProcessingTypes::NO_GEOMETRY_PROCESSING) {
        for (const auto& obj: transparent_objects_render_queue_) {
            use_shader(obj.obj_ptr->get_shader());
            glDepthMask(GL_FALSE);
            obj.obj_ptr->render(obj.draw_mode, true); 
            glDepthMask(GL_TRUE);
        }
    } else if (config_.geometry_processing_type == post_processing::GeometryProcessingTypes::NORMALS_VISUALIZATIONS) {
        auto processing_shader = geometry_processor_.get_geometry_shader(config_.geometry_processing_type);
        for (const auto& obj: transparent_objects_render_queue_) {
            glDepthMask(GL_FALSE);
            use_shader(obj.obj_ptr->get_shader());
            obj.obj_ptr->render(obj.draw_mode, true); 
            use_shader(processing_shader);
            obj.obj_ptr->render(obj.draw_mode, true, processing_shader); 
            glDepthMask(GL_TRUE);
        }

    } else {
        auto processing_shader = geometry_processor_.get_geometry_shader(config_.geometry_processing_type);
        use_shader(processing_shader);
        for (const auto& obj: transparent_objects_render_queue_) {
            glDepthMask(GL_FALSE);
            obj.obj_ptr->render(obj.draw_mode, true, processing_shader); 
            glDepthMask(GL_TRUE);
        }
    }
}

void Renderer::render_scene_object_with_outline(const RenderQueueObject& obj)
{
    glClear(GL_STENCIL_BUFFER_BIT);
    std::shared_ptr<Shader> shader_ptr = obj.obj_ptr->get_shader();
    
    // render normal object with writing to stencil buffer
    // to mark pixels that we have painted 
    glStencilFunc(GL_ALWAYS, 1, 0xFF); // doesn't discard any fragment
    glStencilMask(0xFF); // allow writing to stencil buffer
    use_shader(shader_ptr);
    obj.obj_ptr->render(obj.draw_mode, false);
    obj.obj_ptr->render(obj.draw_mode, true);

    // select outline shader
    shader_ptr = scene_->get_internal_shader(scene::InternalShadersIDS::OUTLINE_SHADER);
    if (shader_ptr == nullptr) return;
    use_shader(shader_ptr);

    glStencilFunc(GL_NOTEQUAL, 1, 0xFF); // discards all fragments whose stencil value is equeal to 1 (we have already drawn a normal model there)
    glStencilMask(0x00); // prevent writing to stencil buffer

    // render object outline
    obj.obj_ptr->render(obj.draw_mode, false, shader_ptr);
    obj.obj_ptr->render(obj.draw_mode, true, shader_ptr);

    // return stencil settings to default
    glStencilMask(0xFF); // allow writing to stencil buffer
    glStencilFunc(GL_ALWAYS, 1, 0xFF); // doesn't discard any fragment
}

void renderer::Renderer::render_shadow_depth_buffer(const std::shared_ptr<Shader> &shader_ptr)
{
    glCullFace(GL_FRONT);
    glClear(GL_DEPTH_BUFFER_BIT);

    // render opaque objects (without anything)
    for (const auto& obj: opaque_objects_render_queue_) {
        obj.obj_ptr->render(obj.draw_mode, false, shader_ptr); 
    }

    // render transparent objects (in two steps)
    for (const auto& obj: transparent_objects_render_queue_) {
        obj.obj_ptr->render(obj.draw_mode, false, shader_ptr);       
    }

    for (const auto& obj: transparent_objects_render_queue_) {
        glDepthMask(GL_FALSE);
        obj.obj_ptr->render(obj.draw_mode, true, shader_ptr); 
        glDepthMask(GL_TRUE);
    }

    glCullFace(GL_BACK);
}

void Renderer::render_scene(GLsizei framebuffer_width, GLsizei framebuffer_height)
{
    profiler_.begin_cpu_profiling_query();
    profiler_.begin_gpu_profiling_query();

    framebuffer_width_ = framebuffer_width;
    framebuffer_height_ = framebuffer_height;

    // render preparations
    scene_lights_buffer_ = scene_->get_lights();

    shadow_frame_buffers_.at(scene::lights::LightType::DIRECTIONAL_LIGHT)->set_layers_count(
        std::count_if(scene_lights_buffer_.cbegin(), scene_lights_buffer_.cend(), 
        [](const std::shared_ptr<scene::lights::LightBase>& l){
            return l->get_type() == scene::lights::LightType::DIRECTIONAL_LIGHT;
        }
    ));
    
    shadow_frame_buffers_.at(scene::lights::LightType::SPOT_LIGHT)->set_layers_count(
        std::count_if(scene_lights_buffer_.cbegin(), scene_lights_buffer_.cend(), 
        [](const std::shared_ptr<scene::lights::LightBase>& l){
            return l->get_type() == scene::lights::LightType::SPOT_LIGHT;
        }
    ));
    
    shadow_frame_buffers_.at(scene::lights::LightType::POINT_LIGHT)->set_layers_count(
        std::count_if(scene_lights_buffer_.cbegin(), scene_lights_buffer_.cend(), 
        [](const std::shared_ptr<scene::lights::LightBase>& l){
            return l->get_type() == scene::lights::LightType::POINT_LIGHT;
        }
    ));


    // render pipeline
    build_rendering_queues();
    upload_per_frame_ubos();
    bind_global_textures();

    do_shadow_map_render();
    do_geometry_path_render();
    do_ssao_path_render();

    // bind framebuffer for hdr render
    hdr_framebuffer_.rescale(framebuffer_width_, framebuffer_height_);
    hdr_framebuffer_.bind();

    do_color_path_render();
    do_forward_path_render(); // transparent objects and light physical objects

    // in case we use postprocessing, pass hdr framebuffer to postprocessor
    if (config_.post_processing_type != post_processing::PostProcessingTypes::NO_POST_PROCESSING) {
        post_processor_.post_process_framebuffer(config_.post_processing_type, hdr_framebuffer_);
        use_shader(nullptr);
        hdr_framebuffer_.bind();
    }

    // gamma rrection stage (common for all render paths)
    hdr_framebuffer_.blit(0, framebuffer_width, framebuffer_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    hdr_framebuffer_.unbind();

    profiler_.end_gpu_profiling_query();
    profiler_.end_cpu_profiling_query();
}

double Renderer::get_gpu_time() const
{
    return profiler_.gpu_elapsed_time();
}

double Renderer::get_cpu_time() const
{
    return profiler_.cpu_elapsed_time();
}

void renderer::Renderer::set_configs(RendererConfig config)
{
    config_ = config;
}