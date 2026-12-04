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
            .color_internal_format = GL_RGBA8,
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
        "shaders_sources/post_processing/blur.comp"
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
    glBindTextureUnit(bind_texture_units::INPUT_POST_PROCESSOR_TEXTURE_TEXTURE_UNIT, input_framebuffer_.get_frame_texture());
    
    post_processing::render_zero_buffer_quad();

    // restore to defaults
    glEnable(GL_DEPTH_TEST);
}

void renderer::post_processing::PostProcessor::post_process_compute(PostProcessingTypes type)
{
    post_processing_shaders_.at(type).use();
    glBindTextureUnit(bind_texture_units::INPUT_POST_PROCESSOR_TEXTURE_TEXTURE_UNIT, input_framebuffer_.get_frame_texture());
    glBindImageTexture(1, output_framebuffer_.get_frame_texture(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8); // replace on bindtextureunit


    // as min size of framebuffer texture equals to 1
    // we add 15 to get 1 workgroup of size (1, 1, 1)
    // in case the texture is 1x1
    glDispatchCompute((output_framebuffer_.get_width() + 15) / WORKGROUP_SIZE_X, (output_framebuffer_.get_height() + 15) / WORKGROUP_SIZE_Y, WORKGROUP_SIZE_Z);
    glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT);

    // blit processed image to viewport bufferS
    output_framebuffer_.blit(0, output_framebuffer_.get_width(), output_framebuffer_.get_height(), GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

void PostProcessor::enable_off_sceen_rendering(GLsizei scr_width, GLsizei scr_height)
{
    output_framebuffer_.rescale(scr_width, scr_height);
    input_framebuffer_.rescale(scr_width, scr_height);
    input_framebuffer_.bind();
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

