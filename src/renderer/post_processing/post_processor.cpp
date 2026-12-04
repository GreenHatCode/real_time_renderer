#include "renderer/post_processing/post_processor.h"
#include <stdexcept>
#include "renderer/constants.h"

using namespace renderer;
using namespace framebuffers;
using namespace post_processing;


PostProcessor::PostProcessor()
    : input_framebuffer_(FrameBuffer::create_post_processing())
    , output_framebuffer_(
        framebuffer_config{
            .width = 1,
            .height = 1,
            .color_internal_format = GL_RGB8,
            .min_filter = GL_NEAREST,
            .mag_filter = GL_NEAREST,
            .has_depth_stencil = false
        })
{
    // fill map with shaders
    post_processing_shaders_.try_emplace(
        PostProcessingTypes::INVERSION, 
        "inversion_shader", 
        "shaders_sources/post_processing/vertex_shader.vert", 
        "shaders_sources/post_processing/inversion.frag"
    );

    post_processing_shaders_.try_emplace(
        PostProcessingTypes::GRAYSCALE, 
        "grayscale_shader", 
        "shaders_sources/post_processing/vertex_shader.vert", 
        "shaders_sources/post_processing/grayscale.frag"
    );

    post_processing_shaders_.try_emplace(
        PostProcessingTypes::BLUR, 
        "blur_shader", 
        "shaders_sources/post_processing/vertex_shader.vert", 
        "shaders_sources/post_processing/blur.frag"
    );

    post_processing_shaders_.try_emplace(
        PostProcessingTypes::EDGE_DETECTION, 
        "edge_detection_shader", 
        "shaders_sources/post_processing/edge_detection.comp"
    );
}

void renderer::post_processing::PostProcessor::post_process_render(PostProcessingTypes type)
{
    glDisable(GL_DEPTH_TEST);
    glClear(GL_COLOR_BUFFER_BIT);
    post_processing_shaders_.at(type).use();

    post_processing_shaders_.at(type).set_uniform("u_screen_texture", 0);
    glBindTextureUnit(bind_texture_units::INPUT_POST_PROCESSOR_TEXTURE_TEXTURE_UNIT, input_framebuffer_.get_frame_texture());
    
    post_processing::render_zero_buffer_quad();

    // restore to defaults
    glEnable(GL_DEPTH_TEST);
}

void renderer::post_processing::PostProcessor::post_process_compute(PostProcessingTypes type)
{
}

void PostProcessor::enable_off_sceen_rendering(GLsizei scr_width, GLsizei scr_height)
{
    output_framebuffer_.rescale(scr_width, scr_height);
    input_framebuffer_.rescale(scr_width, scr_height);
    input_framebuffer_.bind();
    glEnable(GL_DEPTH_TEST);
}

void PostProcessor::do_post_process(PostProcessingTypes type)
{
    input_framebuffer_.unbind();


    switch (type)
    {
    case PostProcessingTypes::INVERSION:
    case PostProcessingTypes::GRAYSCALE:
        post_process_render(type);
        break;
    case PostProcessingTypes::EDGE_DETECTION:
    case PostProcessingTypes::BLUR:
        post_process_compute(type);
        break;
    
    default:
        throw std::runtime_error("Unknown post processing type");
    }

}

