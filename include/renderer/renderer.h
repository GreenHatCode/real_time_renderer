#pragma once
#include "opengl.h"
#include "scene/scene.h"
#include <memory>
#include <vector>
#include "shader/shader.h"
#include "scene/physical_objects/i_render.h"
#include "renderer/simple_profiler.h"
#include "renderer/post_processing/post_processor.h"
#include "renderer/post_processing/geometry_processor.h"
#include "renderer/frame_buffers/i_shadow_frame_buffer.h"
#include "scene/lights/light_base.h"
#include "renderer/frame_buffers/g_framebuffer.h"
#include "renderer/post_processing/ssao_processor.h"
#include "renderer/shaders_ubo_manager.h"
#include "renderer/constants.h"

namespace renderer {

    class Renderer final {
    public:
        struct RendererConfig {
            uint8_t internal_objects_id_mask = 0;
            glm::vec4 clear_color_rgba = glm::vec4(0.0f);
            glm::mat4 view_mat = glm::mat4(1.0f);
            glm::mat4 projection_mat = glm::mat4(1.0f);
            glm::vec3 camera_position = glm::vec3(1.0f);
            post_processing::PostProcessingTypes post_processing_type = post_processing::PostProcessingTypes::NO_POST_PROCESSING;
            post_processing::GeometryProcessingTypes geometry_processing_type = post_processing::GeometryProcessingTypes::NO_GEOMETRY_PROCESSING;
            float gamma = defaults::DEFAULT_GAMMA;
        };

    private:
        struct RenderQueueObject {
            std::shared_ptr<const scene::physical_objects::IRender> obj_ptr;
            float distance_to_viewer;
            GLenum draw_mode;
        };

        RendererConfig config_;

        profiling::SimpleProfiler profiler_;
        const std::shared_ptr<const scene::Scene> scene_;
        Shader* curr_shader_ptr_; // can be a dangling pointer
        std::vector<std::shared_ptr<scene::lights::LightBase>> scene_lights_buffer_;

        SSAOProcessor ssao_processor_;
        post_processing::PostProcessor post_processor_;
        post_processing::GeometryProcessor geometry_processor_;
        framebuffers::GFrameBuffer g_buffer_;
        framebuffers::FrameBuffer hdr_framebuffer_;
        ShadersUBOManager ubo_manager;

        std::vector<RenderQueueObject> opaque_objects_render_queue_;
        std::vector<RenderQueueObject> transparent_objects_render_queue_;
        std::vector<RenderQueueObject> forward_render_render_queue_;


        double profile_gpu_time_;
        double profile_cpu_time_;

        GLsizei framebuffer_width_;
        GLsizei framebuffer_height_;

        std::map<scene::lights::LightType, std::unique_ptr<framebuffers::IShadowFrameBuffer>> shadow_frame_buffers_;

        // uniforms and shaders
        void bind_global_textures();
        void upload_per_frame_ubos();

        void build_rendering_queues();
        void do_shadow_map_render();
        void do_geometry_path_render();
        void do_ssao_path_render();
        void do_color_path_render();
        void do_forward_path_render();
        void use_shader(const std::shared_ptr<Shader> &shader_ptr);
        void render_opaque_scene_objects();
        void render_transparent_scene_objects();
        
        void render_scene_object_with_outline(const RenderQueueObject& obj);

        void render_shadow_depth_buffer(const std::shared_ptr<Shader> &shader_ptr);

    public:
        Renderer(std::shared_ptr<const scene::Scene> scene);
        void render_scene(GLsizei framebuffer_width, GLsizei framebuffer_height);
        double get_gpu_time() const;
        double get_cpu_time() const;

        void set_configs(RendererConfig config);
    };

} // namespace renderer

