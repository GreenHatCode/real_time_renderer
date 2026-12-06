#include "renderer/post_processing/post_processor.h"
#include <stdexcept>
#include "renderer/constants.h"

#include "spdlog/spdlog.h"

using namespace renderer;
using namespace framebuffers;
using namespace post_processing;


PostProcessor::PostProcessor()
    : output_framebuffer_(FrameBuffer::create_hdr())
    , target_fbo_width_(0)
    , target_fbo_height_(0)
    , input_texture_(0)
    , gamma_correction_shader_(
        "gamma_correction_shader",
        "shaders_sources/post_processing/vertex_shader.vert", 
        "shaders_sources/post_processing/gamma_correction.frag"
    )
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

void PostProcessor::post_process_render(PostProcessingTypes type)
{
    output_framebuffer_.bind();
    glDisable(GL_DEPTH_TEST);
    glClear(GL_COLOR_BUFFER_BIT);

    post_processing_shaders_.at(type).use();
    glBindTextureUnit(bind_texture_units::INPUT_POST_PROCESSOR_TEXTURE_TEXTURE_UNIT, input_texture_);
        
    post_processing::render_zero_buffer_quad();

    // restore to defaults
    glEnable(GL_DEPTH_TEST);
    output_framebuffer_.unbind();
}

void PostProcessor::post_process_compute(PostProcessingTypes type)
{
    post_processing_shaders_.at(type).use();
    glBindTextureUnit(bind_texture_units::INPUT_POST_PROCESSOR_TEXTURE_TEXTURE_UNIT, input_texture_);
    glBindImageTexture(1, output_framebuffer_.get_frame_texture(), 0, GL_FALSE, 0, GL_WRITE_ONLY, output_framebuffer_.get_configs().color_internal_format); // replace on bindtextureunit


    // as min size of framebuffer texture equals to 1
    // we add 15 to get 1 workgroup of size (1, 1, 1)
    // in case the texture is 1x1
    glDispatchCompute((target_fbo_width_ + 15) / WORKGROUP_SIZE_X, (target_fbo_height_ + 15) / WORKGROUP_SIZE_Y, WORKGROUP_SIZE_Z);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_FRAMEBUFFER_BARRIER_BIT);
}

void renderer::post_processing::PostProcessor::post_process_framebuffer(PostProcessingTypes type, const framebuffers::FrameBuffer &source_fbo)
{
    input_texture_ = source_fbo.get_frame_texture();
    target_fbo_width_ = source_fbo.get_configs().width;
    target_fbo_height_ = source_fbo.get_configs().height;
    output_framebuffer_.rescale(target_fbo_width_, target_fbo_height_);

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

    // blit post processed texture back to source fbo
    output_framebuffer_.blit(source_fbo.get_fbo(), target_fbo_width_, target_fbo_height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

void renderer::post_processing::PostProcessor::correct_gamma(const framebuffers::FrameBuffer &source_fbo, GLuint output_fbo_descriptor, float gamma)
{
    glBindFramebuffer(GL_FRAMEBUFFER, output_fbo_descriptor);
    glDisable(GL_DEPTH_TEST);
    glClear(GL_COLOR_BUFFER_BIT);

    gamma_correction_shader_.use();
    gamma_correction_shader_.set_uniform("u_gamma", gamma);
    glBindTextureUnit(bind_texture_units::INPUT_POST_PROCESSOR_TEXTURE_TEXTURE_UNIT, source_fbo.get_frame_texture());
        
    post_processing::render_zero_buffer_quad();

    // restore to defaults
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
