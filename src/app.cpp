#include "app.h"
#include "spdlog/spdlog.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "camera/camera_implementation/orbit_camera.h"
#include "camera/camera_implementation/free_camera.h"
#include "scene/lights/point_light.h"
#include "renderer/constants.h"

#include <iostream>

void App::initialize_opengl()
{
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 4);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_STENCIL_BITS, 8);

    window_ = glfwCreateWindow(framebuffer_width_, framebuffer_height_, "Read-Time Renderer", NULL, NULL);
    if (window_ == NULL)
    {
        glfwTerminate();
        throw std::runtime_error("Failed to create GLFW window");
    }
    glfwMakeContextCurrent(window_);
    glfwSetWindowUserPointer(window_, this);
    glfwSetFramebufferSizeCallback(window_, framebuffer_size_callback);
    glfwSetCursorPosCallback(window_, mouse_callback); 
    glfwSetScrollCallback(window_, scroll_callback);

    glfwSetInputMode(window_, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        throw std::runtime_error("Failed to initialize GLAD");
    }

    glfwGetFramebufferSize(window_, &framebuffer_width_, &framebuffer_height_);


    int flags;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);

    if (flags & GL_CONTEXT_FLAG_DEBUG_BIT) {
        glEnable(GL_DEBUG_OUTPUT);
        
        // Ensures callback runs on the thread that triggered the error,
        // making it easy to hit breakpoints directly on the bad GL call.
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS); 
        
        glDebugMessageCallback(openglDebugCallback, nullptr);
        
        // Enable all message groups
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
    }


    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGui::StyleColorsDark();

	ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 460");

    spdlog::info("Initialized opengl");

    print_machine_info();

}

void App::load_default_content()
{
    imgui_window_->load_shader(
        std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_SHADER_NAME), 
        std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_VERTEX_SHADER), 
        std::string(scene::physical_objects::physical_light_object_constants::LIGHT_MODEL_OBJECT_FRAGMENT_SHADER)
    );

    spdlog::info("Loaded default content, please do not delete it");
}

void App::framebuffer_size_callback(GLFWwindow *window, int width, int height)
{
    App* app_ptr = static_cast<App*>(glfwGetWindowUserPointer(window));
    assert(app_ptr);
    app_ptr->framebuffer_size_callback_impl(width, height);
}

void App::mouse_callback(GLFWwindow *window, double xpos, double ypos)
{
    App* app_ptr = static_cast<App*>(glfwGetWindowUserPointer(window));
    assert(app_ptr);
    app_ptr->mouse_callback_impl(xpos, ypos);
}

void App::scroll_callback(GLFWwindow *window, double xoffset, double yoffset)
{
    App* app_ptr = static_cast<App*>(glfwGetWindowUserPointer(window));
    assert(app_ptr);
    app_ptr->scroll_callback_impl(xoffset, yoffset);
}

void App::framebuffer_size_callback_impl(int width, int height)
{
    framebuffer_width_ = width;
    framebuffer_height_ = height;
    glViewport(0, 0, width, height);
}

void App::process_input(GLFWwindow *window)
{
    // quit app
    bool quit_app = glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS && glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;
    if (quit_app) glfwSetWindowShouldClose(window, true);

    bool escape_pressed = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    if (escape_pressed && input_mode_ != InputMode::UI) {
        enter_ui_mode();
    }

    bool lbt_pressed = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT);
    bool imgui_wants_mouse = ImGui::GetIO().WantCaptureMouse;
    if (input_mode_ != InputMode::Viewport && !imgui_wants_mouse && lbt_pressed)
    {
        enter_viewport_mode();
    }

    // viewport mode functions
    if (input_mode_ != InputMode::Viewport) return;

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
        camera_->move(CameraMovement::FORWARD, imgui_window_->get_delta_time());
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
        camera_->move(CameraMovement::BACKWARD, imgui_window_->get_delta_time());
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
        camera_->move(CameraMovement::LEFT, imgui_window_->get_delta_time());
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
        camera_->move(CameraMovement::RIGHT, imgui_window_->get_delta_time());
    if ((glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) || (glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS )) {
        if (glfwGetKey(window, GLFW_KEY_KP_ADD) == GLFW_PRESS) scroll_callback_impl(0, KEYBOARD_SCROLL_DIFF);
        else if (glfwGetKey(window, GLFW_KEY_KP_SUBTRACT) == GLFW_PRESS) scroll_callback_impl(0, -KEYBOARD_SCROLL_DIFF);
    }
}

void App::enter_viewport_mode()
{
    input_mode_ = InputMode::Viewport;
    first_mouse_ = true;
    glfwSetInputMode(window_, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    spdlog::info("Enter viewport mode");
}

void App::enter_ui_mode()
{
    input_mode_ = InputMode::UI;
    glfwSetInputMode(window_, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    spdlog::info("Enter ui mode");
}

App::~App()
{
    renderer_.reset();
    imgui_window_.reset();
    scene_.reset();
    camera_.reset();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    if (window_) {
        glfwDestroyWindow(window_);
    }
    glfwTerminate();
}

void App::mouse_callback_impl(double xpos_in, double ypos_in)
{
    if (input_mode_ != InputMode::Viewport) return;

    float xpos = static_cast<float>(xpos_in);
    float ypos = static_cast<float>(ypos_in);

    if (first_mouse_)
    {
        last_x_ = xpos;
        last_y_ = ypos;
        first_mouse_ = false;
    }

    float xoffset = xpos - last_x_;
    float yoffset = last_y_ - ypos; // reversed since y-coordinates go from bottom to top

    last_x_ = xpos;
    last_y_ = ypos;

    camera_->rotate(xoffset, yoffset);
}

void App::scroll_callback_impl(double xoffset, double yoffset)
{
    if (input_mode_ != InputMode::Viewport) return;
    camera_->zoom(static_cast<float>(yoffset));
}

App::App(uint32_t screen_width, uint32_t screen_height)
    : window_(NULL)
    , first_mouse_(true)
    , last_x_(screen_width/2.0f)
    , last_y_(screen_height/2.0f)
    , framebuffer_width_(screen_width)
    , framebuffer_height_(screen_height)
    , input_mode_(InputMode::UI)
{

    initialize_opengl();

    //configure logging
    spdlog::set_level(spdlog::level::debug);
    
#ifdef FREE_CAMERA
    camera_ = std::make_unique<FreeCamera>(
        Projection::Perspective(45.0f, 0.1f, scene::lights::lighting_constants::DIRECTIONAL_LIGHT_DEFAULT_FAR_PLANE), 
        glm::vec3(0.0f, 0.0f, -10.0f),
        glm::vec3(0.0f, 0.0f, -1.0f)
    );
#else
    camera_ = std::make_unique<OrbitCamera>(Projection::Orthographic(
        95.0f, // ortho size
        scene::lights::lighting_constants::CAMERA_DEFAULT_NEAR_PLANE, 
        scene::lights::lighting_constants::DIRECTIONAL_LIGHT_DEFAULT_FAR_PLANE));
#endif

    assets_storage_ = std::make_shared<scene::AssetsStorage>();
    scene_ = std::make_shared<scene::Scene>(assets_storage_);
    imgui_window_ = std::make_unique<UIWindow>(scene_, assets_storage_);
    renderer_ = std::make_unique<renderer::Renderer>(scene_);

    spdlog::info("Created app with screen size: width={}, height={}", screen_width, screen_height);

    load_default_content();
}

void App::load_sources_debug() 
{
    // mostly incorrect load 
    // normal work only from ui

    imgui_window_->load_shader("PBR_simple", "shaders_sources/pbr_simple/vertex_shader.vert", "shaders_sources/pbr_simple/fragment_shader.frag");

    // imgui_window_->load_model("PBR_simple", "televisor", "resources/televisor/televisor.obj", aiProcess_FlipUVs); 
    // imgui_window_->load_model("PBR_simple", "spider", "resources/assimp-mdb/model-db/Obj/Spider/spider.obj", 0);
    // imgui_window_->load_model("PBR_simple", "window", "resources/transparent_window/tinker.obj", 0);
    // imgui_window_->load_model("PBR_simple", "bread", "resources/bread_normal_mapping/3DBread010_SQ-1K-JPG.obj", 0, glm::vec3(100.0f));
    // imgui_window_->load_model("PBR_simple", "bunny", "resources/stanford-bunny.obj", 0, glm::vec3(50.0f));
    // imgui_window_->load_model("PBR_simple", "multi_cube", "resources/multi_cube/tinker.obj", 0);
    // imgui_window_->load_model("PBR_simple", "robots", "resources/terrarium_bots_nerdscribbles/scene.gltf", aiProcess_FlipUVs);
    imgui_window_->load_model("PBR_simple", "belfast", "resources/belfast_azur_lane_t-pose_3d_model/scene.gltf", aiProcess_FlipUVs);


#if 1
    imgui_window_->add_light("s1", scene::lights::LightType::SPOT_LIGHT);
    imgui_window_->add_light("p1", scene::lights::LightType::POINT_LIGHT, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 20.0f, 20.0f));
    imgui_window_->add_light("dir1",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3( 0.25f, -0.75f,  0.0f), glm::vec3(0.0f));
#else
    imgui_window_->add_light("dir1",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3( 1.0f, -1.0f,  0.0f), glm::vec3(0.0f));
    imgui_window_->add_light("dir2",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3( 0.8f, -1.0f,  0.6f), glm::vec3(0.0f));
    imgui_window_->add_light("dir3",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3( 0.3f, -1.0f,  0.9f), glm::vec3(0.0f));
    imgui_window_->add_light("dir4",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3(-0.3f, -1.0f,  0.9f), glm::vec3(0.0f));
    imgui_window_->add_light("dir5",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3(-0.8f, -1.0f,  0.6f), glm::vec3(0.0f));
    imgui_window_->add_light("dir6",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3(-1.0f, -1.0f,  0.0f), glm::vec3(0.0f));
    imgui_window_->add_light("dir7",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3(-0.8f, -1.0f, -0.6f), glm::vec3(0.0f));
    imgui_window_->add_light("dir8",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3(-0.3f, -1.0f, -0.9f), glm::vec3(0.0f));
    imgui_window_->add_light("dir9",  scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3( 0.3f, -1.0f, -0.9f), glm::vec3(0.0f));
    imgui_window_->add_light("dir10", scene::lights::LightType::DIRECTIONAL_LIGHT, glm::vec3( 0.8f, -1.0f, -0.6f), glm::vec3(0.0f));

    for (int i = 1; i <= 10; ++i) {
        // Add Spot Light
        imgui_window_->add_light(
            "s" + std::to_string(i),
            scene::lights::LightType::SPOT_LIGHT,
            glm::vec3(0.0f, -1.0f, 0.0f),                  // Direction (pointing down)
            glm::vec3(static_cast<float>(i) * 2.0f, 5.0f, 0.0f) // Spaced out position
        );

        // Add Point Light
        imgui_window_->add_light(
            "p" + std::to_string(i),
            scene::lights::LightType::POINT_LIGHT,
            glm::vec3(0.0f, 0.0f, 0.0f),                  // Direction (neutral for point lights)
            glm::vec3(static_cast<float>(i) * 2.0f, 3.0f, 0.0f) // Spaced out position
        );
    }
#endif
}

void App::print_machine_info() const
{
    std::stringstream ss;
    ss << "\n--- Machine info ---" << "\n";

    // platform debug info
    GLint maxTextureUnits = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &maxTextureUnits);
    ss << "GPU maximum fragment samplers: " << maxTextureUnits << "\n";

	// compute query limitations
	int32_t max_compute_work_group_count[3];
	int32_t max_compute_work_group_size[3];
	int32_t max_compute_work_group_invocations;
	for (int32_t idx = 0; idx < 3; idx++) {
		glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_COUNT, idx, &max_compute_work_group_count[idx]);
		glGetIntegeri_v(GL_MAX_COMPUTE_WORK_GROUP_SIZE, idx, &max_compute_work_group_size[idx]);
	}	
	glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &max_compute_work_group_invocations);

	ss << "Compute limitations: " << "\n";
	ss << "maximum number of work groups in X dimension: " << max_compute_work_group_count[0] << "\n";
	ss << "maximum number of work groups in Y dimension: " << max_compute_work_group_count[1] << "\n";
	ss << "maximum number of work groups in Z dimension: " << max_compute_work_group_count[2] << "\n";
	ss << "maximum size of a work group in X dimension: " << max_compute_work_group_size[0] << "\n";
	ss << "maximum size of a work group in Y dimension: " << max_compute_work_group_size[1] << "\n";
	ss << "maximum size of a work group in Z dimension: " << max_compute_work_group_size[2] << "\n";
	ss << "Number of invocations in a single local work group that may be dispatched to a compute shader: " << max_compute_work_group_invocations << "\n";

    spdlog::info(ss.str().c_str());
}

int32_t App::run()
{
    while (!glfwWindowShouldClose(window_))
    {
        process_input(window_);
        ImGui_ImplOpenGL3_NewFrame();   
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        imgui_window_->render_window();
        ImGui::Render();
        
        renderer::Renderer::RendererConfig config;
        config.clear_color_rgba = imgui_window_->get_clear_color();
        config.gamma = imgui_window_->get_gamma();
        config.geometry_processing_type = imgui_window_->get_geometry_processing_type();
        config.internal_objects_id_mask = imgui_window_->get_selected_internal_objects_id_mask();
        config.post_processing_type = imgui_window_->get_post_processing_type();
        config.projection_mat = camera_->projection_matrix(framebuffer_width_, framebuffer_height_);
        config.view_mat = camera_->view_matrix();
        config.camera_position = camera_->get_position();

        renderer_->set_configs(config);
        renderer_->render_scene(framebuffer_width_, framebuffer_height_);

        imgui_window_->set_gpu_time_to_display(renderer_->get_gpu_time());
        imgui_window_->set_cpu_time_to_display(renderer_->get_cpu_time());


        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window_);
        glfwPollEvents();
    }

    return 0;
}
