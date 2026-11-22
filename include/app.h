#pragma once
#include "camera/i_camera.h"
#include "renderer/renderer.h"
#include "scene/scene.h"
#include "ui_window/ui_window.h"
#include "spdlog/spdlog.h"

class App {

    inline static constexpr uint8_t KEYBOARD_SCROLL_DIFF = 2;

    enum class InputMode
    {
        Viewport,
        UI
    };

    std::unique_ptr<ICamera> camera_;
    std::shared_ptr<scene::AssetsStorage> assets_storage_;
    std::shared_ptr<scene::Scene> scene_;
    std::unique_ptr<renderer::Renderer> renderer_;
    std::unique_ptr<UIWindow> imgui_window_;

    GLFWwindow *window_;
    bool first_mouse_;
    float last_x_, last_y_;
    GLsizei framebuffer_width_, framebuffer_height_;
    InputMode input_mode_;

    // initial configuration
    void initialize_opengl();
    void load_default_content();

    // wrappers for C OpenGL api
    static void framebuffer_size_callback(GLFWwindow* window, int width, int height);
    static void mouse_callback(GLFWwindow* window, double xpos, double ypos);
    static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset);

    void framebuffer_size_callback_impl(int width, int height);
    void mouse_callback_impl(double xpos, double ypos);
    void scroll_callback_impl(double xoffset, double yoffset);
    void process_input(GLFWwindow *window);

    // ui behavior
    void enter_viewport_mode();
    void enter_ui_mode();

    static void GLAPIENTRY openglDebugCallback(
        GLenum source,
        GLenum type,
        GLuint id,
        GLenum severity,
        GLsizei length,
        const GLchar* message,
        const void* userParam
    ) {
        // Print critical errors to stderr, other notifications to stdout
        if (type == GL_DEBUG_TYPE_ERROR) {
            spdlog::error("Opengl: {}", message);
        } else {
            spdlog::debug("Opengl: {}", message);
        }
    }

public:
    App(uint32_t screen_width = 800, uint32_t screen_height = 600);
    int32_t run();
    void load_sources_debug();
    ~App();
};