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
    Vec3 center;
    Vec3 normal;
    Material material = Material::Limestone;
};

struct Mesh {
    std::vector<Triangle> triangles;
    Vec3 center;
    bool twoSided = false;
    bool staticGeometry = false;
    float radius = 0.0f;
};

struct Camera {
    Vec3 position;
    Vec3 forward{0.0f, 0.0f, -1.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    float verticalFov = 64.0f;
};

inline bool MeshInCameraFrustum(const Mesh& mesh, const Camera& camera,
                                int viewportWidth, int viewportHeight) {
    if (mesh.radius <= 0.0f || viewportWidth <= 0 || viewportHeight <= 0) return true;
    const Vec3 forward = Normalize(camera.forward);
    const Vec3 right = Normalize(Cross(forward, camera.up));
    const Vec3 cameraUp = Normalize(Cross(right, forward));
    const Vec3 delta = mesh.center - camera.position;
    const float maxDistance = 250.0f + mesh.radius;
    if (DistanceSquared(delta, {}) > maxDistance * maxDistance) return false;
    const float depth = Dot(delta, forward);
    if (depth + mesh.radius < 0.12f) return false;
    const float tanVertical = tanf(DegreesToRadians(camera.verticalFov) * 0.5f);
    const float tanHorizontal = tanVertical * static_cast<float>(viewportWidth) / viewportHeight;
    const float horizontalRadius = mesh.radius * sqrtf(1.0f + tanHorizontal * tanHorizontal);
    const float verticalRadius = mesh.radius * sqrtf(1.0f + tanVertical * tanVertical);
    const float projectedDepth = std::max(0.0f, depth);
    if (fabsf(Dot(delta, right)) > projectedDepth * tanHorizontal + horizontalRadius) return false;
    if (fabsf(Dot(delta, cameraUp)) > projectedDepth * tanVertical + verticalRadius) return false;
    return true;
}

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
    size_t TextureBytes() const;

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
    std::vector<const Triangle*> transparentTriangles_;
    uint64_t submitted_ = 0;
    uint64_t rasterized_ = 0;

    bool LoadBmp(Texture& texture, const std::string& path);
    void DrawTriangle(const Triangle& triangle, Vec3 cameraPosition,
                      Vec3 right, Vec3 cameraUp, Vec3 forward,
                      float focal, float centerX, float centerY, bool transparent);
    void Rasterize(const ScreenVertex& a, const ScreenVertex& b, const ScreenVertex& c,
                   Material material, bool transparent);
    uint32_t Sample(Material material, float u, float v) const;
};

}  // namespace afterlife
