#include "renderer/shaders_ubo_manager.h"

renderer::ShadersUBOManager::ShadersUBOManager()
{
    glCreateBuffers(1, &frame_ubo_);
    glNamedBufferStorage(frame_ubo_, sizeof(FrameUBOData), nullptr, GL_DYNAMIC_STORAGE_BIT);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, 0); // TODO: glBindBufferBase(target, index, buffer), remove magic const from index param

    glCreateBuffers(1, &lights_ubo_);
    glNamedBufferStorage(lights_ubo_, sizeof(LightsUBOData), nullptr, GL_DYNAMIC_STORAGE_BIT);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, 0); // TODO: glBindBufferBase(target, index, buffer), remove magic const from index param
}

void renderer::ShadersUBOManager::upload_frame_ubo_data(const FrameUBOData& data)
{
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, frame_ubo_); // TODO: glBindBufferBase(target, index, buffer), remove magic const from index param
    glNamedBufferSubData(frame_ubo_, 0, sizeof(FrameUBOData), &data);
}

void renderer::ShadersUBOManager::upload_lights_ubo_data(const LightsUBOData& data)
{
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, lights_ubo_); // TODO: glBindBufferBase(target, index, buffer), remove magic const from index param
    glNamedBufferSubData(lights_ubo_, 0, sizeof(LightsUBOData), &data);
}

renderer::ShadersUBOManager::~ShadersUBOManager()
{
    if(frame_ubo_) glDeleteBuffers(1, &frame_ubo_);
    if (lights_ubo_) glDeleteBuffers(1, &lights_ubo_);
}
