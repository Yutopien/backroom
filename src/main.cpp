#include <glad/glad.h>
#include <GLFW/glfw3.h>

#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <windows.h>
#include <imm.h>
#endif

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "Camera.h"
#include "Scene.h"

namespace {
constexpr unsigned int kWindowWidth = 1280;
constexpr unsigned int kWindowHeight = 720;
constexpr float kEyeHeight = 1.65f;
constexpr float kCollisionRadius = 0.30f;
// 默认鼠标灵敏度（摄像机内部还会再乘这个值）；游戏中可用 - / = 调整
constexpr float kMouseSensitivity = 0.07f;

Camera camera(glm::vec3(0.0f, kEyeHeight, 0.0f));
float lastMouseX = kWindowWidth / 2.0f;
float lastMouseY = kWindowHeight / 2.0f;
bool firstMouse = true;
float deltaTime = 0.0f;
float lastFrame = 0.0f;

void framebufferSizeCallback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);
}

void windowFocusCallback(GLFWwindow* window, int focused) {
    (void)window;
    // 重新获得焦点时重置鼠标基准，避免第一帧的巨大位移造成“天旋地转”
    if (focused) {
        firstMouse = true;
    }
}

void mouseCallback(GLFWwindow* window, double xpos, double ypos) {
    (void)window;
    if (firstMouse) {
        lastMouseX = static_cast<float>(xpos);
        lastMouseY = static_cast<float>(ypos);
        firstMouse = false;
    }
    float xoffset = static_cast<float>(xpos) - lastMouseX;
    float yoffset = lastMouseY - static_cast<float>(ypos);
    lastMouseX = static_cast<float>(xpos);
    lastMouseY = static_cast<float>(ypos);

    // 限制单次事件的最大位移，防止 RAW 鼠标或窗口切换时产生异常大跳变
    xoffset = std::clamp(xoffset, -80.0f, 80.0f);
    yoffset = std::clamp(yoffset, -80.0f, 80.0f);
    camera.ProcessMouseMovement(xoffset, yoffset);
}

void scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
    (void)window;
    (void)xoffset;
    camera.ProcessMouseScroll(static_cast<float>(yoffset));
}

void processInput(GLFWwindow* window) {
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, true);
    }
}

std::filesystem::path findShaderDirectory(const char* argv0) {
    std::filesystem::path exeDir = std::filesystem::absolute(argv0).parent_path();
    std::vector<std::filesystem::path> candidates = {
        exeDir / "shaders",
        std::filesystem::current_path() / "shaders",
        exeDir.parent_path().parent_path() / "shaders",
    };
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate / "scene.vert")) {
            return candidate;
        }
    }
    return exeDir / "shaders";
}

bool savePpm(const std::filesystem::path& path, int width, int height,
             const std::vector<unsigned char>& pixels) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << "P6\n" << width << " " << height << "\n255\n";
    for (int y = height - 1; y >= 0; --y) {
        const unsigned char* row = pixels.data() + static_cast<size_t>(y) * width * 3;
        out.write(reinterpret_cast<const char*>(row), static_cast<std::streamsize>(width) * 3);
    }
    return static_cast<bool>(out);
}

void runScreenshotTour(GLFWwindow* window, Scene& scene,
                       const std::filesystem::path& outputDir) {
    std::filesystem::create_directories(outputDir);
    int framebufferWidth = 0;
    int framebufferHeight = 0;
    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
    if (framebufferWidth <= 0 || framebufferHeight <= 0) {
        framebufferWidth = static_cast<int>(kWindowWidth);
        framebufferHeight = static_cast<int>(kWindowHeight);
    }

    const auto views = scene.createTourViews();
    std::cout << "Generating " << views.size() << " tour screenshots into "
              << outputDir.string() << std::endl;

    for (size_t i = 0; i < views.size(); ++i) {
        camera = Camera(views[i].position, glm::vec3(0.0f, 1.0f, 0.0f),
                        views[i].yaw, views[i].pitch);
        camera.MovementSpeed = 3.2f;
        camera.MouseSensitivity = kMouseSensitivity;
        scene.update(static_cast<float>(i) * 1.7f, camera.Position);

        glViewport(0, 0, framebufferWidth, framebufferHeight);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 projection = glm::perspective(
            glm::radians(camera.Zoom),
            static_cast<float>(framebufferWidth) / static_cast<float>(framebufferHeight),
            0.05f, 100.0f);
        glm::mat4 view = camera.GetViewMatrix();
        scene.render(view, projection, camera.Position, framebufferWidth, framebufferHeight);
        glFinish();

        std::vector<unsigned char> pixels(
            static_cast<size_t>(framebufferWidth) * framebufferHeight * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, framebufferWidth, framebufferHeight, GL_RGB, GL_UNSIGNED_BYTE,
                     pixels.data());

        std::ostringstream filename;
        filename << "view_" << std::setw(2) << std::setfill('0') << (i + 1) << ".ppm";
        const std::filesystem::path outputPath = outputDir / filename.str();
        if (savePpm(outputPath, framebufferWidth, framebufferHeight, pixels)) {
            std::cout << "  saved " << outputPath.string() << std::endl;
        } else {
            std::cerr << "  failed to save " << outputPath.string() << std::endl;
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    const bool tourMode = argc > 1 && std::string(argv[1]) == "--tour";
    const std::filesystem::path tourOutput =
        argc > 2 ? std::filesystem::path(argv[2]) : std::filesystem::path("screenshots");

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    if (tourMode) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }

    GLFWwindow* window = glfwCreateWindow(kWindowWidth, kWindowHeight, "Backrooms", nullptr, nullptr);
    if (window == nullptr) {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);

#if defined(_WIN32)
    // 禁用窗口的输入法关联，避免中文 IME 拦截 WASD / 鼠标输入
    if (HWND nativeWindow = glfwGetWin32Window(window)) {
        ImmAssociateContext(nativeWindow, nullptr);
    }
#endif

    glfwSwapInterval(1);

    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetWindowFocusCallback(window, windowFocusCallback);
    if (!tourMode) {
        glfwSetCursorPosCallback(window, mouseCallback);
        glfwSetScrollCallback(window, scrollCallback);
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glfwSetCursorPos(window, kWindowWidth / 2.0, kWindowHeight / 2.0);
        lastMouseX = kWindowWidth / 2.0f;
        lastMouseY = kWindowHeight / 2.0f;
        firstMouse = true;
    }

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cout << "Failed to initialize GLAD" << std::endl;
        glfwTerminate();
        return -1;
    }

    int framebufferWidth = 0;
    int framebufferHeight = 0;
    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
    glViewport(0, 0, framebufferWidth, framebufferHeight);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glClearColor(0.015f, 0.015f, 0.018f, 1.0f);

    const std::filesystem::path shaderDir = findShaderDirectory(argv[0]);
    std::cout << "Shader directory: " << shaderDir.string() << std::endl;

    Scene scene;
    if (!scene.initialize(shaderDir.string())) {
        std::cerr << "Scene initialization failed" << std::endl;
        glfwTerminate();
        return -1;
    }

    if (tourMode) {
        runScreenshotTour(window, scene, tourOutput);
        glfwTerminate();
        return 0;
    }

    glm::vec3 spawn = scene.spawnPosition();
    float spawnYaw = -90.0f;
    if (scene.isWalkable(spawn.x + Scene::CELL_SIZE, spawn.z)) {
        spawnYaw = 0.0f;
    } else if (scene.isWalkable(spawn.x - Scene::CELL_SIZE, spawn.z)) {
        spawnYaw = 180.0f;
    } else if (scene.isWalkable(spawn.x, spawn.z + Scene::CELL_SIZE)) {
        spawnYaw = 90.0f;
    }
    camera = Camera(glm::vec3(spawn.x, spawn.y + kEyeHeight, spawn.z), glm::vec3(0.0f, 1.0f, 0.0f),
                    spawnYaw, 0.0f);
    camera.MovementSpeed = 2.6f;
    camera.MouseSensitivity = kMouseSensitivity;

    std::cout << "Backrooms skeleton started\n"
              << "  seed: " << scene.seed() << "\n"
              << "  walkable cells: " << scene.walkableCellCount() << "\n"
              << "  dead ends: " << scene.deadEndCount() << ", junctions: "
              << scene.junctionCount() << ", corners: " << scene.cornerCount() << "\n"
              << "  straight corridor runs: " << scene.corridorRunCount()
              << ", connected: " << (scene.isConnected() ? "yes" : "no") << "\n"
              << "  floor height range: [" << scene.minFloorHeight() << ", "
              << scene.maxFloorHeight() << "]\n"
              << "  point lights: " << scene.lightCount() << std::endl;

    double lastTitleUpdate = glfwGetTime();
    int framesSinceTitle = 0;
    bool previousMinus = false;
    bool previousEqual = false;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = std::min(currentFrame - lastFrame, 0.05f);
        lastFrame = currentFrame;

        processInput(window);

        // - / = 调整鼠标灵敏度（边沿触发，避免长按时连续变化）
        bool minusDown = glfwGetKey(window, GLFW_KEY_MINUS) == GLFW_PRESS;
        if (minusDown && !previousMinus) {
            camera.MouseSensitivity = std::max(0.005f, camera.MouseSensitivity - 0.005f);
        }
        previousMinus = minusDown;
        bool equalDown = glfwGetKey(window, GLFW_KEY_EQUAL) == GLFW_PRESS;
        if (equalDown && !previousEqual) {
            camera.MouseSensitivity = std::min(0.20f, camera.MouseSensitivity + 0.005f);
        }
        previousEqual = equalDown;

        glm::vec3 forward = glm::vec3(camera.Front.x, 0.0f, camera.Front.z);
        if (glm::length(forward) < 0.0001f) forward = glm::vec3(0.0f, 0.0f, -1.0f);
        forward = glm::normalize(forward);
        glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));

        glm::vec3 moveDirection(0.0f);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) moveDirection += forward;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) moveDirection -= forward;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) moveDirection += right;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) moveDirection -= right;

        if (glm::length(moveDirection) > 0.0f) {
            moveDirection = glm::normalize(moveDirection);
            float speed = camera.MovementSpeed;
            if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) {
                speed *= 1.8f;
            }
            glm::vec3 delta = moveDirection * speed * deltaTime;

            auto canStand = [&](float x, float z) {
                return scene.isWalkable(x - kCollisionRadius, z - kCollisionRadius) &&
                       scene.isWalkable(x + kCollisionRadius, z - kCollisionRadius) &&
                       scene.isWalkable(x - kCollisionRadius, z + kCollisionRadius) &&
                       scene.isWalkable(x + kCollisionRadius, z + kCollisionRadius);
            };

            float nextX = camera.Position.x + delta.x;
            if (canStand(nextX, camera.Position.z)) {
                camera.Position.x = nextX;
            }
            float nextZ = camera.Position.z + delta.z;
            if (canStand(camera.Position.x, nextZ)) {
                camera.Position.z = nextZ;
            }
        }
        camera.Position.y = scene.floorHeightAt(camera.Position.x, camera.Position.z) + kEyeHeight;

        scene.update(currentFrame, camera.Position);

        glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
        if (framebufferWidth > 0 && framebufferHeight > 0) {
            glViewport(0, 0, framebufferWidth, framebufferHeight);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            glm::mat4 projection = glm::perspective(
                glm::radians(camera.Zoom),
                static_cast<float>(framebufferWidth) / static_cast<float>(framebufferHeight),
                0.05f, 100.0f);
            glm::mat4 view = camera.GetViewMatrix();
            scene.render(view, projection, camera.Position, framebufferWidth, framebufferHeight);
        }

        glfwSwapBuffers(window);

        ++framesSinceTitle;
        double now = glfwGetTime();
        if (now - lastTitleUpdate >= 0.5) {
            double fps = framesSinceTitle / (now - lastTitleUpdate);
            std::ostringstream title;
            title << "Backrooms | FPS: " << std::fixed << std::setprecision(0) << fps
                  << " | Pos: (" << std::fixed << std::setprecision(2) << camera.Position.x
                  << ", " << camera.Position.y << ", " << camera.Position.z << ")"
                  << " | Sens: " << std::setprecision(3) << camera.MouseSensitivity;
            glfwSetWindowTitle(window, title.str().c_str());
            lastTitleUpdate = now;
            framesSinceTitle = 0;
        }
    }

    glfwTerminate();
    return 0;
}
