#pragma once 
#include "renderer/frame_buffers/frame_buffer.h"
#include "shader/shader.h"
#include <unordered_map>
#include "renderer/post_processing/common.h"

namespace renderer {
    namespace post_processing {

        class PostProcessor final {
            framebuffers::FrameBuffer output_framebuffer_;
            std::unordered_map<PostProcessingTypes, Shader> post_processing_shaders_;
            Shader gamma_correction_shader_;

            GLsizei target_fbo_width_, target_fbo_height_;
            GLuint input_texture_;

            void post_process_render(PostProcessingTypes type);
            void post_process_compute(PostProcessingTypes type);

        public:
            inline static constexpr uint32_t WORKGROUP_SIZE_X = 16;
            inline static constexpr uint32_t WORKGROUP_SIZE_Y = 16;
            inline static constexpr uint32_t WORKGROUP_SIZE_Z = 1;

            PostProcessor();
            void post_process_framebuffer(PostProcessingTypes type, const framebuffers::FrameBuffer& source_fbo);
            void correct_gamma(const framebuffers::FrameBuffer& source_fbo, GLuint output_fbo_descriptor, float gamma);
        };

    } // namespace post_processing
} // namespace renderer