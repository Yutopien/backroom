#include "Scene.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <utility>
#include <vector>

namespace {
constexpr float kUvScale = 0.45f;

float hash2(int x, int y) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u +
                      static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xffffu) / 65535.0f;
}

unsigned char toByte(float value) {
    return static_cast<unsigned char>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}
}  // namespace

Scene::~Scene() {
    delete sceneShader_;
    delete flatShader_;
    delete minimapShader_;

    if (wallTexture_) glDeleteTextures(1, &wallTexture_);
    if (floorTexture_) glDeleteTextures(1, &floorTexture_);
    if (ceilingTexture_) glDeleteTextures(1, &ceilingTexture_);
    if (minimapTexture_) glDeleteTextures(1, &minimapTexture_);

    destroyMesh(floorMesh_);
    destroyMesh(ceilingMesh_);
    destroyMesh(wallMesh_);
    destroyMesh(lampMesh_);
    destroyMesh(detailMesh_);
    destroyMesh(minimapQuad_);
}

bool Scene::initialize(const std::string& shaderDir) {
    sceneShader_ = new Shader((shaderDir + "/scene.vert").c_str(),
                              (shaderDir + "/scene.frag").c_str());
    flatShader_ = new Shader((shaderDir + "/flat.vert").c_str(),
                             (shaderDir + "/flat.frag").c_str());
    minimapShader_ = new Shader((shaderDir + "/minimap.vert").c_str(),
                                (shaderDir + "/minimap.frag").c_str());

    if (!sceneShader_ || !flatShader_ || !minimapShader_) {
        std::cerr << "Failed to create shader objects\n";
        return false;
    }

    generateLayout();
    buildMeshes();
    buildMinimap();

    wallTexture_ = createProceduralTexture(128, 128, 0);
    floorTexture_ = createProceduralTexture(128, 128, 1);
    ceilingTexture_ = createProceduralTexture(128, 128, 2);

    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    return true;
}

void Scene::generateLayout() {
    std::random_device rd;
    std::uniform_int_distribution<unsigned int> seedDist(1, 0x7fffffffu);

    // 生成并校验；若少数情况不满足“≥6 条走廊、≥1 个分支、连通、有坡度”则换种子重试
    for (int attempt = 0; attempt < 30; ++attempt) {
        seed_ = seedDist(rd);
        std::mt19937 rng(seed_);
        generateMaze(rng);
        buildHeightField(rng);
        computeLayoutStats();

        bool valid = connected_ && walkableCells_ > 80 && corridorRuns_ >= 6 &&
                     corners_ >= 4 && junctions_ >= 1 &&
                     (maxFloorHeight_ - minFloorHeight_) > 0.15f;
        if (valid) break;
    }

    // 选灯位：沿网格较密分布，渲染时只取离相机最近的 MAX_LIGHTS 盏
    std::mt19937 rng(seed_ + 1u);
    lights_.clear();
    std::vector<std::pair<int, int>> candidates;
    for (int z = 1; z < GRID_H - 1; ++z) {
        for (int x = 1; x < GRID_W - 1; ++x) {
            if (grid_[index(x, z)] && (x % 2 == 1) && (z % 2 == 1)) {
                candidates.push_back({x, z});
            }
        }
    }
    if (candidates.size() < 2) {
        candidates.clear();
        for (int z = 1; z < GRID_H - 1 && candidates.size() < 2; ++z) {
            for (int x = 1; x < GRID_W - 1 && candidates.size() < 2; ++x) {
                if (grid_[index(x, z)]) candidates.push_back({x, z});
            }
        }
    }

    std::uniform_real_distribution<float> phase(0.0f, 6.2831853f);
    std::uniform_real_distribution<float> intensityPick(0.72f, 1.15f);
    for (auto [x, z] : candidates) {
        PointLight light;
        light.position = glm::vec3((x + 0.5f) * CELL_SIZE, WALL_HEIGHT - 0.12f,
                                   (z + 0.5f) * CELL_SIZE);
        light.color = glm::vec3(1.0f, 0.93f, 0.74f);
        light.baseIntensity = intensityPick(rng);
        light.intensity = light.baseIntensity;
        light.range = 12.5f;
        light.phase = phase(rng);
        lights_.push_back(light);
    }
}

void Scene::generateMaze(std::mt19937& rng) {
    grid_.assign(GRID_W * GRID_H, 0);

    // 1) 随机深度优先，生成连通迷宫（奇数坐标为房间，偶数坐标为墙/通道）
    grid_[index(1, 1)] = 1;
    std::vector<std::pair<int, int>> stack;
    stack.push_back({1, 1});
    const int dirs[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};

    while (!stack.empty()) {
        auto [x, z] = stack.back();
        std::vector<int> candidates;
        for (int i = 0; i < 4; ++i) {
            int nx = x + dirs[i][0];
            int nz = z + dirs[i][1];
            if (nx > 0 && nx < GRID_W - 1 && nz > 0 && nz < GRID_H - 1 &&
                !grid_[index(nx, nz)]) {
                candidates.push_back(i);
            }
        }
        if (candidates.empty()) {
            stack.pop_back();
            continue;
        }
        std::uniform_int_distribution<int> pick(0, static_cast<int>(candidates.size()) - 1);
        int d = candidates[pick(rng)];
        int nx = x + dirs[d][0];
        int nz = z + dirs[d][1];
        grid_[index((x + nx) / 2, (z + nz) / 2)] = 1;
        grid_[index(nx, nz)] = 1;
        stack.push_back({nx, nz});
    }

    // 2) 随机打通一些墙，形成环路和分支，避免纯树状迷宫太死板
    std::uniform_real_distribution<float> chance(0.0f, 1.0f);
    for (int x = 1; x < GRID_W - 1; ++x) {
        for (int z = 1; z < GRID_H - 1; ++z) {
            if (grid_[index(x, z)]) continue;
            bool horizontal = grid_[index(x - 1, z)] && grid_[index(x + 1, z)] &&
                              !grid_[index(x, z - 1)] && !grid_[index(x, z + 1)];
            bool vertical = grid_[index(x, z - 1)] && grid_[index(x, z + 1)] &&
                            !grid_[index(x - 1, z)] && !grid_[index(x + 1, z)];
            if ((horizontal || vertical) && chance(rng) < 0.20f) {
                grid_[index(x, z)] = 1;
            }
        }
    }

    // 3) 随机挖出几个开阔房间，让场景不只是窄走廊
    std::vector<std::pair<int, int>> roomSeeds;
    for (int z = 1; z < GRID_H - 1; ++z) {
        for (int x = 1; x < GRID_W - 1; ++x) {
            if (grid_[index(x, z)]) roomSeeds.push_back({x, z});
        }
    }
    for (int roomIndex = 0; roomIndex < 4 && !roomSeeds.empty(); ++roomIndex) {
        auto [cx, cz] = roomSeeds[rng() % roomSeeds.size()];
        int roomWidth = 2 + static_cast<int>(rng() % 2);
        int roomHeight = 2 + static_cast<int>(rng() % 2);
        int roomX = std::clamp(cx - roomWidth / 2, 1, GRID_W - roomWidth - 1);
        int roomZ = std::clamp(cz - roomHeight / 2, 1, GRID_H - roomHeight - 1);
        for (int z = roomZ; z < roomZ + roomHeight; ++z) {
            for (int x = roomX; x < roomX + roomWidth; ++x) {
                grid_[index(x, z)] = 1;
            }
        }
    }
}

void Scene::buildHeightField(std::mt19937& rng) {
    heightField_.assign(static_cast<size_t>(GRID_W + 1) * (GRID_H + 1), 0.0f);

    std::vector<std::pair<int, int>> walkable;
    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            if (grid_[index(x, z)]) walkable.push_back({x, z});
        }
    }
    if (walkable.empty()) return;

    std::uniform_int_distribution<int> cellPick(0, static_cast<int>(walkable.size()) - 1);
    std::uniform_int_distribution<int> radiusPick(4, 8);
    std::uniform_real_distribution<float> amplitudePick(0.35f, 0.62f);
    std::uniform_int_distribution<int> signPick(0, 1);

    auto addHill = [&](float centerX, float centerZ, float radius, float amplitude) {
        float radiusSq = radius * radius;
        for (int vz = 0; vz <= GRID_H; ++vz) {
            for (int vx = 0; vx <= GRID_W; ++vx) {
                float dx = static_cast<float>(vx) - centerX;
                float dz = static_cast<float>(vz) - centerZ;
                float distSq = dx * dx + dz * dz;
                if (distSq < radiusSq) {
                    float t = 1.0f - distSq / radiusSq;
                    float& value = heightField_[static_cast<size_t>(vz) * (GRID_W + 1) + vx];
                    value += amplitude * t * t;
                }
            }
        }
    };

    // 1~2 个随机坡地，中心一定落在可走格上，保证每次布局都有上下坡
    int hills = 1 + static_cast<int>(rng() % 2);
    for (int i = 0; i < hills; ++i) {
        auto [cellX, cellZ] = walkable[cellPick(rng)];
        float centerX = cellX + 0.5f;
        float centerZ = cellZ + 0.5f;
        float radius = static_cast<float>(radiusPick(rng));
        float amplitude = amplitudePick(rng) * (signPick(rng) == 0 ? 1.0f : -1.0f);
        addHill(centerX, centerZ, radius, amplitude);
    }

    for (float& height : heightField_) {
        height = std::clamp(height, -0.65f, 0.65f);
    }

    // 极端情况下两座坡互相抵消时，强制补一个上坡
    float minHeight = 0.0f;
    float maxHeight = 0.0f;
    bool first = true;
    for (auto [cellX, cellZ] : walkable) {
        for (int dz = 0; dz <= 1; ++dz) {
            for (int dx = 0; dx <= 1; ++dx) {
                float height = vertexHeight(cellX + dx, cellZ + dz);
                if (first) {
                    minHeight = maxHeight = height;
                    first = false;
                } else {
                    minHeight = std::min(minHeight, height);
                    maxHeight = std::max(maxHeight, height);
                }
            }
        }
    }
    if (maxHeight - minHeight < 0.15f) {
        auto [cellX, cellZ] = walkable.front();
        addHill(cellX + 0.5f, cellZ + 0.5f, 6.0f, 0.55f);
        for (float& height : heightField_) {
            height = std::clamp(height, -0.65f, 0.65f);
        }
    }
}

void Scene::computeLayoutStats() {
    walkableCells_ = 0;
    deadEnds_ = 0;
    junctions_ = 0;
    corners_ = 0;
    corridorRuns_ = 0;
    connected_ = true;

    std::vector<unsigned char> visited(static_cast<size_t>(GRID_W) * GRID_H, 0);
    int firstWalkable = -1;

    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            if (!grid_[index(x, z)]) continue;
            ++walkableCells_;
            if (firstWalkable < 0) firstWalkable = index(x, z);

            int neighbors = 0;
            bool left = x > 0 && grid_[index(x - 1, z)];
            bool right = x + 1 < GRID_W && grid_[index(x + 1, z)];
            bool up = z > 0 && grid_[index(x, z - 1)];
            bool down = z + 1 < GRID_H && grid_[index(x, z + 1)];
            neighbors = (left ? 1 : 0) + (right ? 1 : 0) + (up ? 1 : 0) + (down ? 1 : 0);

            if (neighbors == 1) ++deadEnds_;
            if (neighbors >= 3) ++junctions_;
            if (neighbors == 2) {
                bool straightHorizontal = left && right && !up && !down;
                bool straightVertical = up && down && !left && !right;
                if (!straightHorizontal && !straightVertical) ++corners_;
            }
        }
    }

    // BFS 连通性检查
    if (firstWalkable >= 0) {
        std::vector<int> stack{firstWalkable};
        visited[firstWalkable] = 1;
        int reached = 0;
        while (!stack.empty()) {
            int current = stack.back();
            stack.pop_back();
            ++reached;
            int x = current % GRID_W;
            int z = current / GRID_W;
            const int offsets[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            for (const auto& offset : offsets) {
                int nx = x + offset[0];
                int nz = z + offset[1];
                if (!inBounds(nx, nz) || !grid_[index(nx, nz)]) continue;
                int next = index(nx, nz);
                if (!visited[next]) {
                    visited[next] = 1;
                    stack.push_back(next);
                }
            }
        }
        connected_ = (reached == walkableCells_);
    }

    // 统计横向/纵向的连续直线走廊段（长度 >= 2 格）
    for (int z = 0; z < GRID_H; ++z) {
        int run = 0;
        for (int x = 0; x < GRID_W; ++x) {
            if (grid_[index(x, z)]) {
                ++run;
            } else {
                if (run >= 2) ++corridorRuns_;
                run = 0;
            }
        }
        if (run >= 2) ++corridorRuns_;
    }
    for (int x = 0; x < GRID_W; ++x) {
        int run = 0;
        for (int z = 0; z < GRID_H; ++z) {
            if (grid_[index(x, z)]) {
                ++run;
            } else {
                if (run >= 2) ++corridorRuns_;
                run = 0;
            }
        }
        if (run >= 2) ++corridorRuns_;
    }

    // 计算地面高度的实际范围
    minFloorHeight_ = 0.0f;
    maxFloorHeight_ = 0.0f;
    bool firstHeight = true;
    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            if (!grid_[index(x, z)]) continue;
            for (int dz = 0; dz <= 1; ++dz) {
                for (int dx = 0; dx <= 1; ++dx) {
                    float height = vertexHeight(x + dx, z + dz);
                    if (firstHeight) {
                        minFloorHeight_ = maxFloorHeight_ = height;
                        firstHeight = false;
                    } else {
                        minFloorHeight_ = std::min(minFloorHeight_, height);
                        maxFloorHeight_ = std::max(maxFloorHeight_, height);
                    }
                }
            }
        }
    }
}

float Scene::vertexHeight(int x, int z) const {
    x = std::clamp(x, 0, GRID_W);
    z = std::clamp(z, 0, GRID_H);
    return heightField_[static_cast<size_t>(z) * (GRID_W + 1) + x];
}

float Scene::floorHeightAt(float x, float z) const {
    float gridX = x / CELL_SIZE;
    float gridZ = z / CELL_SIZE;
    int x0 = static_cast<int>(std::floor(gridX));
    int z0 = static_cast<int>(std::floor(gridZ));
    float fx = gridX - static_cast<float>(x0);
    float fz = gridZ - static_cast<float>(z0);

    x0 = std::clamp(x0, 0, GRID_W - 1);
    z0 = std::clamp(z0, 0, GRID_H - 1);
    fx = std::clamp(fx, 0.0f, 1.0f);
    fz = std::clamp(fz, 0.0f, 1.0f);

    float h00 = vertexHeight(x0, z0);
    float h10 = vertexHeight(x0 + 1, z0);
    float h01 = vertexHeight(x0, z0 + 1);
    float h11 = vertexHeight(x0 + 1, z0 + 1);

    float top = glm::mix(h00, h10, fx);
    float bottom = glm::mix(h01, h11, fx);
    return glm::mix(top, bottom, fz);
}

std::vector<Scene::TourView> Scene::createTourViews() const {
    auto openDepth = [this](int x, int z, int dx, int dz) {
        int depth = 0;
        int cx = x + dx;
        int cz = z + dz;
        while (inBounds(cx, cz) && grid_[index(cx, cz)] && depth < 12) {
            ++depth;
            cx += dx;
            cz += dz;
        }
        return depth;
    };

    auto bestDirectionYaw = [&](int x, int z) {
        const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int bestDx = 0;
        int bestDz = -1;
        int bestDepth = -1;
        for (const auto& dir : dirs) {
            int depth = openDepth(x, z, dir[0], dir[1]);
            if (depth > bestDepth) {
                bestDepth = depth;
                bestDx = dir[0];
                bestDz = dir[1];
            }
        }
        if (bestDx > 0) return 0.0f;
        if (bestDx < 0) return 180.0f;
        if (bestDz > 0) return 90.0f;
        return -90.0f;
    };

    std::vector<TourView> views;
    std::vector<int> usedCells;

    auto addView = [&](int x, int z) {
        int cell = index(x, z);
        if (std::find(usedCells.begin(), usedCells.end(), cell) != usedCells.end()) return;
        usedCells.push_back(cell);
        TourView view;
        view.position = glm::vec3((x + 0.5f) * CELL_SIZE,
                                  floorHeightAt((x + 0.5f) * CELL_SIZE, (z + 0.5f) * CELL_SIZE) +
                                      1.65f,
                                  (z + 0.5f) * CELL_SIZE);
        view.yaw = bestDirectionYaw(x, z);
        view.pitch = -3.0f;
        views.push_back(view);
    };

    auto isWalkableCell = [&](int x, int z) {
        return inBounds(x, z) && grid_[index(x, z)] != 0;
    };

    // 1) 把地图分成 3 x 2 个区域，每个区域选一个最开阔的格子
    for (int zoneZ = 0; zoneZ < 2; ++zoneZ) {
        for (int zoneX = 0; zoneX < 3; ++zoneX) {
            int xBegin = zoneX * GRID_W / 3;
            int xEnd = (zoneX + 1) * GRID_W / 3;
            int zBegin = zoneZ * GRID_H / 2;
            int zEnd = (zoneZ + 1) * GRID_H / 2;
            int bestX = -1;
            int bestZ = -1;
            float bestScore = -1e30f;
            for (int z = zBegin; z < zEnd; ++z) {
                for (int x = xBegin; x < xEnd; ++x) {
                    if (!isWalkableCell(x, z)) continue;
                    int neighbors = 0;
                    if (x > 0 && grid_[index(x - 1, z)]) ++neighbors;
                    if (x + 1 < GRID_W && grid_[index(x + 1, z)]) ++neighbors;
                    if (z > 0 && grid_[index(x, z - 1)]) ++neighbors;
                    if (z + 1 < GRID_H && grid_[index(x, z + 1)]) ++neighbors;
                    float height = std::abs(floorHeightAt((x + 0.5f) * CELL_SIZE,
                                                          (z + 0.5f) * CELL_SIZE));
                    float score = static_cast<float>(neighbors) * 100.0f + height * 25.0f;
                    if (score > bestScore) {
                        bestScore = score;
                        bestX = x;
                        bestZ = z;
                    }
                }
            }
            if (bestX >= 0) addView(bestX, bestZ);
        }
    }

    // 2) 补一个最高/最低的坡地视角，突出上下坡
    {
        int bestX = -1;
        int bestZ = -1;
        float bestHeight = -1.0f;
        for (int z = 1; z < GRID_H - 1; ++z) {
            for (int x = 1; x < GRID_W - 1; ++x) {
                if (!isWalkableCell(x, z)) continue;
                int bestDepth = 0;
                const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& dir : dirs) {
                    bestDepth = std::max(bestDepth, openDepth(x, z, dir[0], dir[1]));
                }
                if (bestDepth < 2) continue;
                float height = std::abs(floorHeightAt((x + 0.5f) * CELL_SIZE,
                                                      (z + 0.5f) * CELL_SIZE));
                if (height > bestHeight) {
                    bestHeight = height;
                    bestX = x;
                    bestZ = z;
                }
            }
        }
        if (bestX >= 0) addView(bestX, bestZ);
    }

    // 3) 补一个离灯最远的暗处视角，体现不同光照条件
    {
        int bestX = -1;
        int bestZ = -1;
        float bestDistance = -1.0f;
        for (int z = 1; z < GRID_H - 1; ++z) {
            for (int x = 1; x < GRID_W - 1; ++x) {
                if (!isWalkableCell(x, z)) continue;
                int bestDepth = 0;
                const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& dir : dirs) {
                    bestDepth = std::max(bestDepth, openDepth(x, z, dir[0], dir[1]));
                }
                if (bestDepth < 3) continue;
                glm::vec3 p((x + 0.5f) * CELL_SIZE, 1.65f, (z + 0.5f) * CELL_SIZE);
                float nearest = 1e30f;
                for (const auto& light : lights_) {
                    glm::vec3 delta = light.position - p;
                    nearest = std::min(nearest, glm::dot(delta, delta));
                }
                if (nearest > bestDistance) {
                    bestDistance = nearest;
                    bestX = x;
                    bestZ = z;
                }
            }
        }
        if (bestX >= 0) addView(bestX, bestZ);
    }

    return views;
}

void Scene::buildMeshes() {
    std::vector<Vertex> floorVerts;
    std::vector<Vertex> ceilingVerts;
    std::vector<Vertex> wallVerts;

    auto pushQuad = [](std::vector<Vertex>& out, const glm::vec3& p0, const glm::vec3& p1,
                       const glm::vec3& p2, const glm::vec3& p3, const glm::vec3& normal,
                       const glm::vec2& t0, const glm::vec2& t1, const glm::vec2& t2,
                       const glm::vec2& t3) {
        out.push_back({p0, normal, t0});
        out.push_back({p1, normal, t1});
        out.push_back({p2, normal, t2});
        out.push_back({p0, normal, t0});
        out.push_back({p2, normal, t2});
        out.push_back({p3, normal, t3});
    };

    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            if (!grid_[index(x, z)]) continue;

            float x0 = x * CELL_SIZE;
            float x1 = (x + 1) * CELL_SIZE;
            float z0 = z * CELL_SIZE;
            float z1 = (z + 1) * CELL_SIZE;
            float h00 = vertexHeight(x, z);
            float h10 = vertexHeight(x + 1, z);
            float h01 = vertexHeight(x, z + 1);
            float h11 = vertexHeight(x + 1, z + 1);

            // 地面（四个角的高度来自连续高度场，形成上坡/下坡）
            glm::vec3 floorNormal = glm::normalize(
                glm::cross(glm::vec3(x0, h01, z1) - glm::vec3(x0, h00, z0),
                           glm::vec3(x1, h10, z0) - glm::vec3(x0, h00, z0)));
            pushQuad(floorVerts, {x0, h00, z0}, {x1, h10, z0}, {x1, h11, z1},
                     {x0, h01, z1}, floorNormal,
                     {x0 * kUvScale, z0 * kUvScale}, {x1 * kUvScale, z0 * kUvScale},
                     {x1 * kUvScale, z1 * kUvScale}, {x0 * kUvScale, z1 * kUvScale});

            // 天花板
            pushQuad(ceilingVerts, {x0, WALL_HEIGHT, z1}, {x1, WALL_HEIGHT, z1},
                     {x1, WALL_HEIGHT, z0}, {x0, WALL_HEIGHT, z0},
                     {0.0f, -1.0f, 0.0f},
                     {x0 * kUvScale, z1 * kUvScale}, {x1 * kUvScale, z1 * kUvScale},
                     {x1 * kUvScale, z0 * kUvScale}, {x0 * kUvScale, z0 * kUvScale});

            // 西墙（墙脚跟随地面高度；法线朝房间内部 +X）
            if (!inBounds(x - 1, z) || !grid_[index(x - 1, z)]) {
                pushQuad(wallVerts, {x0, h00, z0}, {x0, h01, z1},
                         {x0, WALL_HEIGHT, z1}, {x0, WALL_HEIGHT, z0},
                         {1.0f, 0.0f, 0.0f},
                         {z0 * kUvScale, 0.0f}, {z1 * kUvScale, 0.0f},
                         {z1 * kUvScale, WALL_HEIGHT * kUvScale},
                         {z0 * kUvScale, WALL_HEIGHT * kUvScale});
            }
            // 东墙（法线朝房间内部 -X）
            if (!inBounds(x + 1, z) || !grid_[index(x + 1, z)]) {
                pushQuad(wallVerts, {x1, h11, z1}, {x1, h10, z0},
                         {x1, WALL_HEIGHT, z0}, {x1, WALL_HEIGHT, z1},
                         {-1.0f, 0.0f, 0.0f},
                         {z1 * kUvScale, 0.0f}, {z0 * kUvScale, 0.0f},
                         {z0 * kUvScale, WALL_HEIGHT * kUvScale},
                         {z1 * kUvScale, WALL_HEIGHT * kUvScale});
            }
            // 北墙（法线朝房间内部 +Z）
            if (!inBounds(x, z - 1) || !grid_[index(x, z - 1)]) {
                pushQuad(wallVerts, {x1, h10, z0}, {x0, h00, z0},
                         {x0, WALL_HEIGHT, z0}, {x1, WALL_HEIGHT, z0},
                         {0.0f, 0.0f, 1.0f},
                         {x1 * kUvScale, 0.0f}, {x0 * kUvScale, 0.0f},
                         {x0 * kUvScale, WALL_HEIGHT * kUvScale},
                         {x1 * kUvScale, WALL_HEIGHT * kUvScale});
            }
            // 南墙（法线朝房间内部 -Z）
            if (!inBounds(x, z + 1) || !grid_[index(x, z + 1)]) {
                pushQuad(wallVerts, {x0, h01, z1}, {x1, h11, z1},
                         {x1, WALL_HEIGHT, z1}, {x0, WALL_HEIGHT, z1},
                         {0.0f, 0.0f, -1.0f},
                         {x0 * kUvScale, 0.0f}, {x1 * kUvScale, 0.0f},
                         {x1 * kUvScale, WALL_HEIGHT * kUvScale},
                         {x0 * kUvScale, WALL_HEIGHT * kUvScale});
            }
        }
    }

    floorMesh_ = uploadMesh(floorVerts);
    ceilingMesh_ = uploadMesh(ceilingVerts);
    wallMesh_ = uploadMesh(wallVerts);

    // ------------------------------------------------------------------
    // 场景细节（全部用平面几何 + 纯色 shader，不使用外部贴图/模型）
    // ------------------------------------------------------------------
    std::vector<FlatVertex> detailVerts;
    auto pushFlatQuad = [](std::vector<FlatVertex>& out, const glm::vec3& p0,
                           const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                           const glm::vec3& color) {
        out.push_back({p0, color});
        out.push_back({p1, color});
        out.push_back({p2, color});
        out.push_back({p0, color});
        out.push_back({p2, color});
        out.push_back({p3, color});
    };

    const glm::vec3 baseboardColor(0.075f, 0.060f, 0.045f);
    const glm::vec3 doorFrameColor(0.16f, 0.14f, 0.11f);
    const glm::vec3 doorColor(0.045f, 0.035f, 0.028f);
    const glm::vec3 ventColor(0.018f, 0.018f, 0.020f);
    const glm::vec3 holeColor(0.004f, 0.004f, 0.006f);

    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            if (!grid_[index(x, z)]) continue;

            float x0 = x * CELL_SIZE;
            float x1 = (x + 1) * CELL_SIZE;
            float z0 = z * CELL_SIZE;
            float z1 = (z + 1) * CELL_SIZE;
            float h00 = vertexHeight(x, z);
            float h10 = vertexHeight(x + 1, z);
            float h01 = vertexHeight(x, z + 1);
            float h11 = vertexHeight(x + 1, z + 1);

            const float stripHeight = 0.13f;
            const float inset = 0.012f;

            // 踢脚线：每面靠墙的墙脚一条深色窄带
            if (!inBounds(x - 1, z) || !grid_[index(x - 1, z)]) {
                pushFlatQuad(detailVerts,
                             {x0 + inset, h00, z0}, {x0 + inset, h01, z1},
                             {x0 + inset, h01 + stripHeight, z1},
                             {x0 + inset, h00 + stripHeight, z0}, baseboardColor);
            }
            if (!inBounds(x + 1, z) || !grid_[index(x + 1, z)]) {
                pushFlatQuad(detailVerts,
                             {x1 - inset, h11, z1}, {x1 - inset, h10, z0},
                             {x1 - inset, h10 + stripHeight, z0},
                             {x1 - inset, h11 + stripHeight, z1}, baseboardColor);
            }
            if (!inBounds(x, z - 1) || !grid_[index(x, z - 1)]) {
                pushFlatQuad(detailVerts,
                             {x1 - inset, h10, z0 + inset}, {x0 + inset, h00, z0 + inset},
                             {x0 + inset, h00 + stripHeight, z0 + inset},
                             {x1 - inset, h10 + stripHeight, z0 + inset}, baseboardColor);
            }
            if (!inBounds(x, z + 1) || !grid_[index(x, z + 1)]) {
                pushFlatQuad(detailVerts,
                             {x0 + inset, h01, z1 - inset}, {x1 - inset, h11, z1 - inset},
                             {x1 - inset, h11 + stripHeight, z1 - inset},
                             {x0 + inset, h01 + stripHeight, z1 - inset}, baseboardColor);
            }

            // 少量暗门：在部分墙面上画一个深色门板 + 稍亮的门框
            if ((x * 31 + z * 17) % 53 == 0) {
                float cx = (x0 + x1) * 0.5f;
                float cz = (z0 + z1) * 0.5f;
                const float halfDoor = 0.43f;
                const float doorHeight = 1.98f;
                if (!inBounds(x - 1, z) || !grid_[index(x - 1, z)]) {
                    float bottom = (h00 + h01) * 0.5f;
                    pushFlatQuad(detailVerts,
                                 {x0 + 0.016f, bottom, cz - halfDoor - 0.07f},
                                 {x0 + 0.016f, bottom, cz + halfDoor + 0.07f},
                                 {x0 + 0.016f, bottom + doorHeight + 0.10f, cz + halfDoor + 0.07f},
                                 {x0 + 0.016f, bottom + doorHeight + 0.10f, cz - halfDoor - 0.07f},
                                 doorFrameColor);
                    pushFlatQuad(detailVerts,
                                 {x0 + 0.020f, bottom, cz - halfDoor},
                                 {x0 + 0.020f, bottom, cz + halfDoor},
                                 {x0 + 0.020f, bottom + doorHeight, cz + halfDoor},
                                 {x0 + 0.020f, bottom + doorHeight, cz - halfDoor}, doorColor);
                } else if (!inBounds(x + 1, z) || !grid_[index(x + 1, z)]) {
                    float bottom = (h10 + h11) * 0.5f;
                    pushFlatQuad(detailVerts,
                                 {x1 - 0.016f, bottom, cz + halfDoor + 0.07f},
                                 {x1 - 0.016f, bottom, cz - halfDoor - 0.07f},
                                 {x1 - 0.016f, bottom + doorHeight + 0.10f, cz - halfDoor - 0.07f},
                                 {x1 - 0.016f, bottom + doorHeight + 0.10f, cz + halfDoor + 0.07f},
                                 doorFrameColor);
                    pushFlatQuad(detailVerts,
                                 {x1 - 0.020f, bottom, cz + halfDoor},
                                 {x1 - 0.020f, bottom, cz - halfDoor},
                                 {x1 - 0.020f, bottom + doorHeight, cz - halfDoor},
                                 {x1 - 0.020f, bottom + doorHeight, cz + halfDoor}, doorColor);
                } else if (!inBounds(x, z - 1) || !grid_[index(x, z - 1)]) {
                    float bottom = (h00 + h10) * 0.5f;
                    pushFlatQuad(detailVerts,
                                 {cx + halfDoor + 0.07f, bottom, z0 + 0.016f},
                                 {cx - halfDoor - 0.07f, bottom, z0 + 0.016f},
                                 {cx - halfDoor - 0.07f, bottom + doorHeight + 0.10f, z0 + 0.016f},
                                 {cx + halfDoor + 0.07f, bottom + doorHeight + 0.10f, z0 + 0.016f},
                                 doorFrameColor);
                    pushFlatQuad(detailVerts,
                                 {cx + halfDoor, bottom, z0 + 0.020f},
                                 {cx - halfDoor, bottom, z0 + 0.020f},
                                 {cx - halfDoor, bottom + doorHeight, z0 + 0.020f},
                                 {cx + halfDoor, bottom + doorHeight, z0 + 0.020f}, doorColor);
                } else if (!inBounds(x, z + 1) || !grid_[index(x, z + 1)]) {
                    float bottom = (h01 + h11) * 0.5f;
                    pushFlatQuad(detailVerts,
                                 {cx - halfDoor - 0.07f, bottom, z1 - 0.016f},
                                 {cx + halfDoor + 0.07f, bottom, z1 - 0.016f},
                                 {cx + halfDoor + 0.07f, bottom + doorHeight + 0.10f, z1 - 0.016f},
                                 {cx - halfDoor - 0.07f, bottom + doorHeight + 0.10f, z1 - 0.016f},
                                 doorFrameColor);
                    pushFlatQuad(detailVerts,
                                 {cx - halfDoor, bottom, z1 - 0.020f},
                                 {cx + halfDoor, bottom, z1 - 0.020f},
                                 {cx + halfDoor, bottom + doorHeight, z1 - 0.020f},
                                 {cx - halfDoor, bottom + doorHeight, z1 - 0.020f}, doorColor);
                }
            }

            // 天花板通风口（避开灯位，避免和灯管重叠）
            if ((x * 19 + z * 23) % 89 == 0 && !(x % 2 == 1 && z % 2 == 1)) {
                float cx = (x0 + x1) * 0.5f;
                float cz = (z0 + z1) * 0.5f;
                const float halfX = 0.40f;
                const float halfZ = 0.22f;
                float y = WALL_HEIGHT - 0.025f;
                pushFlatQuad(detailVerts,
                             {cx - halfX, y, cz - halfZ}, {cx + halfX, y, cz - halfZ},
                             {cx + halfX, y, cz + halfZ}, {cx - halfX, y, cz + halfZ},
                             ventColor);
            }

            // 偶尔缺失的天花板格（一块深色“洞”，避开灯位）
            if ((x * 11 + z * 7) % 131 == 0 && !(x % 2 == 1 && z % 2 == 1)) {
                float cx = (x0 + x1) * 0.5f;
                float cz = (z0 + z1) * 0.5f;
                const float half = 0.42f;
                float y = WALL_HEIGHT - 0.018f;
                pushFlatQuad(detailVerts,
                             {cx - half, y, cz - half}, {cx + half, y, cz - half},
                             {cx + half, y, cz + half}, {cx - half, y, cz + half},
                             holeColor);
            }
        }
    }
    detailMesh_ = uploadFlatMesh(detailVerts);

    // 灯管：每个点光源位置上方放一块发光矩形（用纯色 shader 绘制）
    std::vector<FlatVertex> lampVerts;
    glm::vec3 lampColor(1.0f, 0.97f, 0.76f);
    for (const auto& light : lights_) {
        float cx = light.position.x;
        float cz = light.position.z;
        const float halfX = 0.55f;
        const float halfZ = 0.16f;
        float y = WALL_HEIGHT - 0.04f;

        auto push = [&](float px, float pz) {
            lampVerts.push_back({{px, y, pz}, lampColor});
        };
        // 两个三角形组成灯管矩形
        push(cx - halfX, cz - halfZ);
        push(cx + halfX, cz - halfZ);
        push(cx + halfX, cz + halfZ);
        push(cx - halfX, cz - halfZ);
        push(cx + halfX, cz + halfZ);
        push(cx - halfX, cz + halfZ);
    }
    lampMesh_ = uploadFlatMesh(lampVerts);
}

void Scene::buildMinimap() {
    minimapBase_.resize(static_cast<size_t>(GRID_W) * GRID_H * 3);
    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            size_t offset = (static_cast<size_t>(z) * GRID_W + x) * 3;
            bool walkable = grid_[index(x, z)] != 0;
            unsigned char base = walkable ? 92 : 18;
            unsigned char variation = walkable ? static_cast<unsigned char>((x * 7 + z * 13) % 18) : 0;
            minimapBase_[offset + 0] = static_cast<unsigned char>(base + variation);
            minimapBase_[offset + 1] = static_cast<unsigned char>(base + variation - 4);
            minimapBase_[offset + 2] = static_cast<unsigned char>(base / 2 + variation);
        }
    }
    minimapPixels_ = minimapBase_;

    glGenTextures(1, &minimapTexture_);
    glBindTexture(GL_TEXTURE_2D, minimapTexture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, GRID_W, GRID_H, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 minimapPixels_.data());
    glBindTexture(GL_TEXTURE_2D, 0);

    const float quad[] = {
        -1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f,
    };
    glGenVertexArrays(1, &minimapQuad_.vao);
    glGenBuffers(1, &minimapQuad_.vbo);
    glBindVertexArray(minimapQuad_.vao);
    glBindBuffer(GL_ARRAY_BUFFER, minimapQuad_.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glBindVertexArray(0);
    minimapQuad_.count = 6;
}

void Scene::updateMinimapMarker(const glm::vec3& playerPos) {
    int gx = std::clamp(static_cast<int>(playerPos.x / CELL_SIZE), 0, GRID_W - 1);
    int gz = std::clamp(static_cast<int>(playerPos.z / CELL_SIZE), 0, GRID_H - 1);
    if (gx == markerCellX_ && gz == markerCellZ_) return;
    markerCellX_ = gx;
    markerCellZ_ = gz;

    minimapPixels_ = minimapBase_;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            int x = gx + dx;
            int z = gz + dz;
            if (!inBounds(x, z)) continue;
            size_t offset = (static_cast<size_t>(z) * GRID_W + x) * 3;
            minimapPixels_[offset + 0] = 255;
            minimapPixels_[offset + 1] = 205;
            minimapPixels_[offset + 2] = 70;
        }
    }

    glBindTexture(GL_TEXTURE_2D, minimapTexture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GRID_W, GRID_H, GL_RGB, GL_UNSIGNED_BYTE,
                    minimapPixels_.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Scene::update(float timeSeconds, const glm::vec3& playerPos) {
    // 找出离玩家最近的一盏灯，让它做最明显的“坏灯管”闪烁
    int nearestLight = -1;
    float nearestDistance = 1e30f;
    for (int i = 0; i < static_cast<int>(lights_.size()); ++i) {
        glm::vec3 delta = lights_[i].position - playerPos;
        float distanceSq = glm::dot(delta, delta);
        if (distanceSq < nearestDistance) {
            nearestDistance = distanceSq;
            nearestLight = i;
        }
    }

    for (size_t i = 0; i < lights_.size(); ++i) {
        float flicker = 0.95f + 0.05f * std::sin(timeSeconds * 2.0f + lights_[i].phase);
        if (static_cast<int>(i) == nearestLight) {
            float wave = std::sin(timeSeconds * 7.0f + lights_[i].phase) *
                         std::sin(timeSeconds * 2.3f + 1.7f);
            flicker = 0.72f + 0.28f * (0.5f + 0.5f * wave);
        }
        lights_[i].intensity = lights_[i].baseIntensity * flicker;
    }
    updateMinimapMarker(playerPos);
}

void Scene::render(const glm::mat4& view, const glm::mat4& projection,
                   const glm::vec3& viewPos, int framebufferWidth, int framebufferHeight) {
    glUseProgram(sceneShader_->ID);
    sceneShader_->setMat4("uView", view);
    sceneShader_->setMat4("uProjection", projection);
    sceneShader_->setVec3("uViewPos", viewPos);
    sceneShader_->setVec3("uFogColor", glm::vec3(0.045f, 0.043f, 0.038f));
    sceneShader_->setFloat("uFogStart", 5.0f);
    sceneShader_->setFloat("uFogEnd", 26.0f);
    sceneShader_->setFloat("uAmbient", 0.14f);
    sceneShader_->setVec2("uResolution", glm::vec2(framebufferWidth, framebufferHeight));

    // 只把离相机最近的 MAX_LIGHTS 盏灯传给着色器，保证走廊里总有灯可照
    std::vector<std::pair<float, int>> sortedLights;
    sortedLights.reserve(lights_.size());
    for (int i = 0; i < static_cast<int>(lights_.size()); ++i) {
        glm::vec3 delta = lights_[i].position - viewPos;
        sortedLights.push_back({glm::dot(delta, delta), i});
    }
    std::sort(sortedLights.begin(), sortedLights.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    int count = std::min(static_cast<int>(sortedLights.size()), MAX_LIGHTS);
    glm::vec3 positions[MAX_LIGHTS];
    glm::vec3 colors[MAX_LIGHTS];
    float intensities[MAX_LIGHTS];
    float ranges[MAX_LIGHTS];
    for (int i = 0; i < count; ++i) {
        const PointLight& light = lights_[sortedLights[i].second];
        positions[i] = light.position;
        colors[i] = light.color;
        intensities[i] = light.intensity;
        ranges[i] = light.range;
    }
    glUniform1i(glGetUniformLocation(sceneShader_->ID, "uLightCount"), count);
    glUniform3fv(glGetUniformLocation(sceneShader_->ID, "uLightPositions"), count,
                 glm::value_ptr(positions[0]));
    glUniform3fv(glGetUniformLocation(sceneShader_->ID, "uLightColors"), count,
                 glm::value_ptr(colors[0]));
    glUniform1fv(glGetUniformLocation(sceneShader_->ID, "uLightIntensities"), count,
                 intensities);
    glUniform1fv(glGetUniformLocation(sceneShader_->ID, "uLightRanges"), count, ranges);
    glUniform1i(glGetUniformLocation(sceneShader_->ID, "uTexture"), 0);

    glActiveTexture(GL_TEXTURE0);
    auto drawMesh = [](const Mesh& mesh, GLuint texture) {
        glBindTexture(GL_TEXTURE_2D, texture);
        glBindVertexArray(mesh.vao);
        glDrawArrays(GL_TRIANGLES, 0, mesh.count);
    };
    drawMesh(floorMesh_, floorTexture_);
    drawMesh(ceilingMesh_, ceilingTexture_);
    drawMesh(wallMesh_, wallTexture_);
    glBindVertexArray(0);

    // 灯管（纯色）
    glUseProgram(flatShader_->ID);
    flatShader_->setMat4("uView", view);
    flatShader_->setMat4("uProjection", projection);
    glBindVertexArray(lampMesh_.vao);
    glDrawArrays(GL_TRIANGLES, 0, lampMesh_.count);
    glBindVertexArray(detailMesh_.vao);
    glDrawArrays(GL_TRIANGLES, 0, detailMesh_.count);
    glBindVertexArray(0);

    // 右上角俯视小地图
    int mapSize = std::min(220, std::min(framebufferWidth, framebufferHeight) / 3);
    int margin = 16;
    glDisable(GL_DEPTH_TEST);
    glViewport(framebufferWidth - mapSize - margin, framebufferHeight - mapSize - margin,
               mapSize, mapSize);
    glUseProgram(minimapShader_->ID);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, minimapTexture_);
    glUniform1i(glGetUniformLocation(minimapShader_->ID, "uMap"), 0);
    glBindVertexArray(minimapQuad_.vao);
    glDrawArrays(GL_TRIANGLES, 0, minimapQuad_.count);
    glBindVertexArray(0);
    glUseProgram(0);
    glViewport(0, 0, framebufferWidth, framebufferHeight);
    glEnable(GL_DEPTH_TEST);
}

bool Scene::isWalkable(float x, float z) const {
    int gx = static_cast<int>(std::floor(x / CELL_SIZE));
    int gz = static_cast<int>(std::floor(z / CELL_SIZE));
    if (!inBounds(gx, gz)) return false;
    return grid_[index(gx, gz)] != 0;
}

glm::vec3 Scene::spawnPosition() const {
    int bestX = GRID_W / 2;
    int bestZ = GRID_H / 2;
    int bestScore = INT_MIN;
    for (int z = 0; z < GRID_H; ++z) {
        for (int x = 0; x < GRID_W; ++x) {
            if (!grid_[index(x, z)]) continue;
            int neighbors = 0;
            if (x > 0 && grid_[index(x - 1, z)]) ++neighbors;
            if (x + 1 < GRID_W && grid_[index(x + 1, z)]) ++neighbors;
            if (z > 0 && grid_[index(x, z - 1)]) ++neighbors;
            if (z + 1 < GRID_H && grid_[index(x, z + 1)]) ++neighbors;

            int dx = x - GRID_W / 2;
            int dz = z - GRID_H / 2;
            int distance = dx * dx + dz * dz;
            // 优先选岔路口（空间更开阔），同分时选靠近地图中心的
            int score = neighbors * 1000 - distance;
            if (score > bestScore) {
                bestScore = score;
                bestX = x;
                bestZ = z;
            }
        }
    }
    float centerX = (bestX + 0.5f) * CELL_SIZE;
    float centerZ = (bestZ + 0.5f) * CELL_SIZE;
    return glm::vec3(centerX, floorHeightAt(centerX, centerZ), centerZ);
}

Scene::Mesh Scene::uploadMesh(const std::vector<Vertex>& vertices) {
    Mesh mesh;
    if (vertices.empty()) return mesh;

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));
    glBindVertexArray(0);
    mesh.count = static_cast<GLsizei>(vertices.size());
    return mesh;
}

Scene::Mesh Scene::uploadFlatMesh(const std::vector<FlatVertex>& vertices) {
    Mesh mesh;
    if (vertices.empty()) return mesh;

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(FlatVertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FlatVertex),
                          reinterpret_cast<void*>(offsetof(FlatVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(FlatVertex),
                          reinterpret_cast<void*>(offsetof(FlatVertex, color)));
    glBindVertexArray(0);
    mesh.count = static_cast<GLsizei>(vertices.size());
    return mesh;
}

void Scene::destroyMesh(Mesh& mesh) {
    if (mesh.vbo) glDeleteBuffers(1, &mesh.vbo);
    if (mesh.vao) glDeleteVertexArrays(1, &mesh.vao);
    mesh = Mesh{};
}

GLuint Scene::createProceduralTexture(int width, int height, int kind) {
    std::vector<unsigned char> data(static_cast<size_t>(width) * height * 3);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float r = 0.0f, g = 0.0f, b = 0.0f;
            float noise = hash2(x, y);

            if (kind == 0) {  // 墙纸：竖条纹 + 上下污渍 + 噪声
                float base = 0.60f + 0.035f * std::sin(x * 0.33f) + 0.025f * (noise - 0.5f);
                if (x % 16 < 2) base *= 0.70f;
                if (y < height * 0.10f) base *= 0.72f;
                float stain = 0.0f;
                if (y > height * 0.72f) {
                    stain = 0.10f * (0.5f + 0.5f * std::sin(x * 0.07f + y * 0.11f));
                }
                float blot = std::sin(x * 0.061f) * std::sin(y * 0.047f);
                if (blot > 0.82f) base *= 0.84f;
                float drip = 0.5f + 0.5f * std::sin(x * 0.37f + 1.7f);
                if (drip > 0.86f && y < height * 0.55f) base *= 0.88f;
                r = base * 1.02f + stain * 1.1f;
                g = base * 0.94f + stain * 0.75f;
                b = base * 0.70f + stain * 0.40f;
            } else if (kind == 1) {  // 地毯：颗粒噪声 + 大面积污渍 + 拼缝
                float base = 0.23f + 0.11f * noise;
                float patch = std::sin(x * 0.043f + y * 0.027f) *
                              std::sin(x * 0.019f - y * 0.034f);
                if (patch > 0.55f) base *= 0.72f;
                if (patch < -0.68f) base *= 1.08f;
                if (x % 32 == 0 || y % 32 == 0) base *= 0.78f;
                if (x % 32 < 2 || y % 32 < 2) base *= 0.86f;
                r = base * 1.05f;
                g = base * 0.93f;
                b = base * 0.72f;
            } else {  // 天花板：方形吊顶 + 水渍 + 噪声
                float base = 0.47f + 0.05f * noise;
                if (x % 24 < 1 || y % 24 < 1) base *= 0.76f;
                float stain = std::sin(x * 0.077f + 1.3f) * std::sin(y * 0.063f);
                if (stain > 0.70f) base *= 0.74f;
                if (((x / 24) * 7 + (y / 24) * 11) % 9 == 2) base *= 0.90f;
                r = base;
                g = base * 0.98f;
                b = base * 0.90f;
            }

            size_t offset = (static_cast<size_t>(y) * width + x) * 3;
            data[offset + 0] = toByte(r);
            data[offset + 1] = toByte(g);
            data[offset + 2] = toByte(b);
        }
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 data.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}
