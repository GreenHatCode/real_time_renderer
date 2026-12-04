#pragma once 
#include "renderer/frame_buffers/frame_buffer.h"
#include "shader/shader.h"
#include <unordered_map>
#include "renderer/post_processing/common.h"

namespace renderer {
    namespace post_processing {

        class PostProcessor final {
            framebuffers::FrameBuffer input_framebuffer_;
            framebuffers::FrameBuffer output_framebuffer_;
            std::unordered_map<PostProcessingTypes, Shader> post_processing_shaders_;

            void post_process_render(PostProcessingTypes type);
            void post_process_compute(PostProcessingTypes type);

        public:
            inline static constexpr uint32_t WORKGROUP_SIZE_X = 16;
            inline static constexpr uint32_t WORKGROUP_SIZE_Y = 16;
            inline static constexpr uint32_t WORKGROUP_SIZE_Z = 1;

            PostProcessor();
            void enable_off_sceen_rendering(GLsizei scr_width, GLsizei scr_height);
            void do_post_process(PostProcessingTypes type); 
        };

    } // namespace post_processing
} // namespace renderer