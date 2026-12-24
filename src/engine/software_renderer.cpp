#include "software_renderer.hpp"

#include <algorithm>
#include <math.h>
#include <cstdio>
#include <cstring>

namespace afterlife {
namespace {

uint16_t ReadU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t ReadU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

float Edge(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

uint8_t Channel(uint32_t color, int shift) { return static_cast<uint8_t>((color >> shift) & 0xffu); }
uint32_t Pack(uint8_t r, uint8_t g, uint8_t b) {
    return 0xff000000u | (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}
uint8_t ScaleChannel(uint8_t value, float scale) {
    return static_cast<uint8_t>(Clamp(static_cast<float>(value) * scale, 0.0f, 255.0f));
}

}  // namespace

SoftwareRenderer::SoftwareRenderer(int width, int height)
    : width_(width), height_(height),
      color_(static_cast<size_t>(width) * height),
      depth_(static_cast<size_t>(width) * height) {
    transparentTriangles_.reserve(2048);
}

bool SoftwareRenderer::LoadBmp(Texture& texture, const std::string& path) {
    FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    uint8_t header[54]{};
    if (std::fread(header, 1, sizeof(header), file) != sizeof(header) ||
        header[0] != 'B' || header[1] != 'M' || ReadU32(header + 30) != 0) {
        std::fclose(file);
        return false;
    }
    const uint32_t pixelOffset = ReadU32(header + 10);
    const int32_t width = static_cast<int32_t>(ReadU32(header + 18));
    const int32_t signedHeight = static_cast<int32_t>(ReadU32(header + 22));
    const uint16_t planes = ReadU16(header + 26);
    const uint16_t bitsPerPixel = ReadU16(header + 28);
    if (width < 1 || signedHeight == 0 || signedHeight == INT32_MIN || planes != 1 ||
        (bitsPerPixel != 24 && bitsPerPixel != 32)) {
        std::fclose(file);
        return false;
    }
    const int height = signedHeight < 0 ? -signedHeight : signedHeight;
    if (width > 4096 || height > 4096) {
        std::fclose(file);
        return false;
    }
    const int bytesPerPixel = bitsPerPixel / 8;
    const int stride = ((width * bytesPerPixel + 3) / 4) * 4;
    std::vector<uint8_t> row(static_cast<size_t>(stride));
    texture.width = width;
    texture.height = height;
    texture.pixels.resize(static_cast<size_t>(width) * height);
    if (std::fseek(file, static_cast<long>(pixelOffset), SEEK_SET) != 0) {
        std::fclose(file);
        return false;
    }
    for (int y = 0; y < height; ++y) {
        if (std::fread(row.data(), 1, static_cast<size_t>(stride), file) != static_cast<size_t>(stride)) {
            std::fclose(file);
            return false;
        }
        const int dstY = signedHeight < 0 ? y : height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const uint8_t* px = &row[static_cast<size_t>(x) * bytesPerPixel];
            texture.pixels[static_cast<size_t>(dstY) * width + x] = Pack(px[2], px[1], px[0]);
        }
    }
    std::fclose(file);
    return true;
}

const uint32_t* SoftwareRenderer::TexturePixels(Material material) const {
    const Texture& texture = textures_[static_cast<size_t>(material)];
    return texture.pixels.empty() ? nullptr : texture.pixels.data();
}

int SoftwareRenderer::TextureWidth(Material material) const {
    return textures_[static_cast<size_t>(material)].width;
}

int SoftwareRenderer::TextureHeight(Material material) const {
    return textures_[static_cast<size_t>(material)].height;
}

size_t SoftwareRenderer::TextureBytes() const {
    size_t bytes = 0;
    for (const Texture& texture : textures_) bytes += texture.pixels.capacity() * sizeof(uint32_t);
    return bytes;
}

bool SoftwareRenderer::LoadTextures(const std::string& directory) {
    static const char* names[] = {
        "asphalt.bmp", "paving.bmp", "brick.bmp", "limestone.bmp", "glass.bmp", "metal.bmp",
        "wood.bmp", "shirt.bmp", "trousers.bmp", "shoes.bmp", "skin.bmp", "foliage.bmp", "roadpaint.bmp", "sign.bmp"
    };
    for (size_t i = 0; i < textures_.size(); ++i) {
        std::string path = directory;
        if (!path.empty() && path[path.size() - 1] != '/') path += '/';
        path += names[i];
        if (!LoadBmp(textures_[i], path)) return false;
    }
    return true;
}

uint32_t SoftwareRenderer::Sample(Material material, float u, float v) const {
    const Texture& texture = textures_[static_cast<size_t>(material)];
    if (texture.width == 0 || texture.height == 0) return Pack(255, 0, 255);
    u -= floor(u);
    v -= floor(v);
    int x = static_cast<int>(u * texture.width);
    int y = static_cast<int>((1.0f - v) * texture.height);
    x = std::max(0, std::min(texture.width - 1, x));
    y = std::max(0, std::min(texture.height - 1, y));
    return texture.pixels[static_cast<size_t>(y) * texture.width + x];
}

void SoftwareRenderer::DrawTriangle(const Triangle& triangle, Vec3 cameraPosition,
                                    Vec3 right, Vec3 cameraUp, Vec3 forward,
                                    float focal, float centerX, float centerY, bool transparent) {
    constexpr float kNear = 0.12f;
    constexpr float kFar = 250.0f;
    CameraVertex input[3];
    for (int i = 0; i < 3; ++i) {
        const Vec3 relative = triangle.v[i].position - cameraPosition;
        input[i] = {Dot(relative, right), Dot(relative, cameraUp), Dot(relative, forward),
                    triangle.v[i].uv.x, triangle.v[i].uv.y, triangle.v[i].light};
    }

    // Clip against the near plane before perspective division.
    CameraVertex polygon[4];
    int count = 0;
    CameraVertex previous = input[2];
    bool previousInside = previous.z >= kNear;
    for (int i = 0; i < 3; ++i) {
        const CameraVertex current = input[i];
        const bool currentInside = current.z >= kNear;
        if (currentInside != previousInside) {
            const float t = (kNear - previous.z) / (current.z - previous.z);
            polygon[count++] = {
                Lerp(previous.x, current.x, t), Lerp(previous.y, current.y, t), kNear,
                Lerp(previous.u, current.u, t), Lerp(previous.v, current.v, t),
                Lerp(previous.light, current.light, t)
            };
        }
        if (currentInside) polygon[count++] = current;
        previous = current;
        previousInside = currentInside;
    }
    if (count < 3) return;

    ScreenVertex projected[4];
    for (int i = 0; i < count; ++i) {
        if (polygon[i].z > kFar) return;
        const float inverseZ = 1.0f / polygon[i].z;
        projected[i] = {centerX + polygon[i].x * focal * inverseZ,
                        centerY - polygon[i].y * focal * inverseZ,
                        polygon[i].z, polygon[i].u, polygon[i].v, polygon[i].light};
    }
    for (int i = 1; i < count - 1; ++i)
        Rasterize(projected[0], projected[i], projected[i + 1], triangle.material, transparent);
}

void SoftwareRenderer::Rasterize(const ScreenVertex& a, const ScreenVertex& b, const ScreenVertex& c,
                                 Material material, bool transparent) {
    ++submitted_;
    const float area = Edge(a.x, a.y, b.x, b.y, c.x, c.y);
    if (fabsf(area) < 0.0001f) return;
    const int minX = std::max(0, static_cast<int>(floor(std::min(a.x, std::min(b.x, c.x)))));
    const int maxX = std::min(width_ - 1, static_cast<int>(ceil(std::max(a.x, std::max(b.x, c.x)))));
    const int minY = std::max(0, static_cast<int>(floor(std::min(a.y, std::min(b.y, c.y)))));
    const int maxY = std::min(height_ - 1, static_cast<int>(ceil(std::max(a.y, std::max(b.y, c.y)))));
    if (minX > maxX || minY > maxY) return;
    ++rasterized_;

    const float aq = 1.0f / a.z, bq = 1.0f / b.z, cq = 1.0f / c.z;
    const float auq = a.u * aq, buq = b.u * bq, cuq = c.u * cq;
    const float avq = a.v * aq, bvq = b.v * bq, cvq = c.v * cq;
    const float alq = a.light * aq, blq = b.light * bq, clq = c.light * cq;
    const double waStepX = static_cast<double>(c.y - b.y) / area;
    const double wbStepX = static_cast<double>(a.y - c.y) / area;
    for (int y = minY; y <= maxY; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        double wa = Edge(b.x, b.y, c.x, c.y, static_cast<float>(minX) + 0.5f, py) / area;
        double wb = Edge(c.x, c.y, a.x, a.y, static_cast<float>(minX) + 0.5f, py) / area;
        size_t index = static_cast<size_t>(y) * width_ + minX;
        for (int x = minX; x <= maxX; ++x, ++index, wa += waStepX, wb += wbStepX) {
            const float waFloat = static_cast<float>(wa);
            const float wbFloat = static_cast<float>(wb);
            const float wc = 1.0f - waFloat - wbFloat;
            if (waFloat < -0.0001f || wbFloat < -0.0001f || wc < -0.0001f) continue;
            const float q = waFloat * aq + wbFloat * bq + wc * cq;
            if (q <= 0.0f) continue;
            const float inverseQ = 1.0f / q;
            const float z = inverseQ;
            if (z >= depth_[index]) continue;
            const float u = (waFloat * auq + wbFloat * buq + wc * cuq) / q;
            const float v = (waFloat * avq + wbFloat * bvq + wc * cvq) / q;
            const float light = Clamp((waFloat * alq + wbFloat * blq + wc * clq) / q, 0.25f, 1.28f);
            const uint32_t texel = Sample(material, u, v);
            const float fog = Clamp((z - 40.0f) / 65.0f, 0.0f, 0.58f);
            uint8_t r = static_cast<uint8_t>(ScaleChannel(Channel(texel, 16), light) * (1.0f - fog) + 116 * fog);
            uint8_t g = static_cast<uint8_t>(ScaleChannel(Channel(texel, 8), light) * (1.0f - fog) + 139 * fog);
            uint8_t blue = static_cast<uint8_t>(ScaleChannel(Channel(texel, 0), light) * (1.0f - fog) + 152 * fog);
            if (transparent) {
                constexpr float alpha = 0.38f;
                const uint32_t under = color_[index];
                r = static_cast<uint8_t>(r * alpha + Channel(under, 16) * (1.0f - alpha));
                g = static_cast<uint8_t>(g * alpha + Channel(under, 8) * (1.0f - alpha));
                blue = static_cast<uint8_t>(blue * alpha + Channel(under, 0) * (1.0f - alpha));
            }
            color_[index] = Pack(r, g, blue);
            if (!transparent) depth_[index] = z;
        }
    }
}

void SoftwareRenderer::Render(const std::vector<const Mesh*>& meshes, const Camera& camera) {
    std::fill(color_.begin(), color_.end(), Pack(117, 143, 160));
    std::fill(depth_.begin(), depth_.end(), 100000.0f);
    submitted_ = 0;
    rasterized_ = 0;
    const Vec3 forward = Normalize(camera.forward);
    const Vec3 right = Normalize(Cross(forward, {0.0f, 1.0f, 0.0f}));
    const Vec3 cameraUp = Normalize(Cross(right, forward));
    const float focal = static_cast<float>(height_) / (2.0f * tanf(DegreesToRadians(camera.verticalFov) * 0.5f));
    const float centerX = width_ * 0.5f;
    const float centerY = height_ * 0.5f;

    transparentTriangles_.clear();
    for (const Mesh* mesh : meshes) {
        if (!mesh || !MeshInCameraFrustum(*mesh, camera, width_, height_)) continue;
        for (const Triangle& source : mesh->triangles) {
            if (!mesh->twoSided && Dot(source.normal, camera.position - source.center) <= 0.0f)
                continue;
            if (source.material == Material::Glass) {
                transparentTriangles_.push_back(&source);
                continue;
            }
            DrawTriangle(source, camera.position, right, cameraUp, forward, focal,
                         centerX, centerY, false);
        }
    }
    for (const Triangle* glass : transparentTriangles_) {
        DrawTriangle(*glass, camera.position, right, cameraUp, forward, focal,
                     centerX, centerY, true);
    }
}

}  // namespace afterlife
