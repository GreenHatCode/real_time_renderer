#pragma once
#include <cstdint>
#include <string>
#include <type_traits>
#include <unordered_map>
#include "shader/uniform_uploader.h"

class Shader
{
    uint32_t shader_program_id_;
    std::unordered_map<std::string, int32_t> cached_uniform_locations_;
    std::string name_;

public:
    inline static constexpr uint32_t COMPUTE_WORK_GROUP_DIMENSION_SIZE = 1024;

    Shader(const std::string& name, const std::string& vertex_path, const std::string& fragment_path, const std::string& geometry_path = "");
    Shader(const std::string& name, const std::string& compute_path);
    void use();
    std::string get_name() const;
    ~Shader();

    template <typename T>
    void set_uniform(const std::string &name, const T &value)
    {
        using CleanT = std::remove_cvref_t<T>;
        detail::UniformUploader<CleanT>::upload(get_uniform_location(name), value);
    }

private:
    inline static void check_errors(unsigned int shader, GLenum type);
    GLint get_uniform_location(const std::string &name);
    inline static uint32_t create_shader(const char *file, GLenum type);

    static const char* shader_type_to_string(GLenum type);
};
