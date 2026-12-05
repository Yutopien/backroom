#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>
#include <random>

#include "Shader.h"

struct PointLight {
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f, 0.95f, 0.8f};
    float intensity = 1.0f;
    float baseIntensity = 1.0f;
    float range = 14.0f;
    float phase = 0.0f;
};

class Scene {
public:
    static constexpr int GRID_W = 29;
    static constexpr int GRID_H = 29;
    static constexpr float CELL_SIZE = 2.6f;
    static constexpr float WALL_HEIGHT = 3.0f;
    static constexpr int MAX_LIGHTS = 16;

    struct TourView {
        glm::vec3 position{0.0f};
        float yaw = -90.0f;
        float pitch = -3.0f;
    };

    Scene() = default;
    ~Scene();

    bool initialize(const std::string& shaderDir);
    void update(float timeSeconds, const glm::vec3& playerPos);
    void render(const glm::mat4& view, const glm::mat4& projection,
                const glm::vec3& viewPos, int framebufferWidth, int framebufferHeight);

    bool isWalkable(float x, float z) const;
    glm::vec3 spawnPosition() const;
    float floorHeightAt(float x, float z) const;
    std::vector<TourView> createTourViews() const;
    unsigned int seed() const { return seed_; }
    int walkableCellCount() const { return walkableCells_; }
    int deadEndCount() const { return deadEnds_; }
    int junctionCount() const { return junctions_; }
    int cornerCount() const { return corners_; }
    int corridorRunCount() const { return corridorRuns_; }
    bool isConnected() const { return connected_; }
    float minFloorHeight() const { return minFloorHeight_; }
    float maxFloorHeight() const { return maxFloorHeight_; }
    int lightCount() const { return (int)lights_.size(); }

private:
    struct Vertex {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;
    };

    struct FlatVertex {
        glm::vec3 position;
        glm::vec3 color;
    };

    struct Mesh {
        GLuint vao = 0;
        GLuint vbo = 0;
        GLsizei count = 0;
    };

    std::vector<unsigned char> grid_;  // 1 = 可走, 0 = 墙
    std::vector<float> heightField_;   // (GRID_W+1) x (GRID_H+1) 个网格顶点的高度
    unsigned int seed_ = 0;
    int walkableCells_ = 0;
    int deadEnds_ = 0;
    int junctions_ = 0;
    int corners_ = 0;
    int corridorRuns_ = 0;
    bool connected_ = true;
    float minFloorHeight_ = 0.0f;
    float maxFloorHeight_ = 0.0f;

    std::vector<PointLight> lights_;

    Shader* sceneShader_ = nullptr;
    Shader* flatShader_ = nullptr;
    Shader* minimapShader_ = nullptr;

    GLuint wallTexture_ = 0;
    GLuint floorTexture_ = 0;
    GLuint ceilingTexture_ = 0;

    Mesh floorMesh_;
    Mesh ceilingMesh_;
    Mesh wallMesh_;
    Mesh lampMesh_;
    Mesh detailMesh_;
    Mesh minimapQuad_;

    GLuint minimapTexture_ = 0;
    std::vector<unsigned char> minimapBase_;
    std::vector<unsigned char> minimapPixels_;
    int markerCellX_ = -1;
    int markerCellZ_ = -1;

    void generateLayout();
    void generateMaze(std::mt19937& rng);
    void buildHeightField(std::mt19937& rng);
    void computeLayoutStats();
    void buildMeshes();
    void buildMinimap();
    void updateMinimapMarker(const glm::vec3& playerPos);

    float vertexHeight(int x, int z) const;
    Mesh uploadMesh(const std::vector<Vertex>& vertices);
    Mesh uploadFlatMesh(const std::vector<FlatVertex>& vertices);
    static void destroyMesh(Mesh& mesh);
    GLuint createProceduralTexture(int width, int height, int kind);

    int index(int x, int z) const { return z * GRID_W + x; }
    bool inBounds(int x, int z) const {
        return x >= 0 && x < GRID_W && z >= 0 && z < GRID_H;
    }
};
