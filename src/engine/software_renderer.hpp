#pragma once

#include "math.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace afterlife {

enum class Material : uint8_t {
    Asphalt,
    Paving,
    Brick,
    Limestone,
    Glass,
    Metal,
    Wood,
    Shirt,
    Trousers,
    Shoes,
    Skin,
    Foliage,
    RoadPaint,
    Sign,
    Count
};

struct Vertex {
    Vec3 position;
    Vec2 uv;
    float light = 1.0f;
};

struct Triangle {
    Vertex v[3];
    Material material = Material::Limestone;
};

struct Mesh {
    std::vector<Triangle> triangles;
    Vec3 center;
    bool twoSided = false;
    float radius = 0.0f;
};

struct Camera {
    Vec3 position;
    Vec3 forward{0.0f, 0.0f, -1.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    float verticalFov = 64.0f;
};

class SoftwareRenderer {
public:
    SoftwareRenderer(int width, int height);
    bool LoadTextures(const std::string& directory);
    void Render(const std::vector<const Mesh*>& meshes, const Camera& camera);

    int Width() const { return width_; }
    int Height() const { return height_; }
    const std::vector<uint32_t>& Pixels() const { return color_; }
    std::vector<uint32_t>& MutablePixels() { return color_; }
    uint64_t TrianglesSubmitted() const { return submitted_; }
    uint64_t TrianglesRasterized() const { return rasterized_; }
    const uint32_t* TexturePixels(Material material) const;
    int TextureWidth(Material material) const;
    int TextureHeight(Material material) const;

private:
    struct Texture {
        int width = 0;
        int height = 0;
        std::vector<uint32_t> pixels;
    };
    struct CameraVertex {
        float x, y, z;
        float u, v, light;
    };
    struct ScreenVertex {
        float x, y, z;
        float u, v, light;
    };

    int width_;
    int height_;
    std::vector<uint32_t> color_;
    std::vector<float> depth_;
    std::array<Texture, static_cast<size_t>(Material::Count)> textures_{};
    uint64_t submitted_ = 0;
    uint64_t rasterized_ = 0;

    bool LoadBmp(Texture& texture, const std::string& path);
    void DrawTriangle(const Triangle& triangle, Vec3 right, Vec3 cameraUp, Vec3 forward,
                      float focal, float centerX, float centerY);
    void Rasterize(const ScreenVertex& a, const ScreenVertex& b, const ScreenVertex& c,
                   Material material);
    uint32_t Sample(Material material, float u, float v) const;
};

}  // namespace afterlife
