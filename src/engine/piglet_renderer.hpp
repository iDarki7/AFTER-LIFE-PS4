#pragma once

#include "software_renderer.hpp"

#include <array>
#include <cstdint>
#include <vector>

#include <orbis/Pigletv2VSH.h>

namespace afterlife {

// GPU path for the game's existing Mesh/Camera/Material input. Piglet owns the
// display surface when active; the caller may keep SoftwareRenderer for the
// software fallback and for drawing the current pixel-art UI overlay.
class PigletRenderer {
public:
    PigletRenderer() = default;
    ~PigletRenderer();
    PigletRenderer(const PigletRenderer&) = delete;
    PigletRenderer& operator=(const PigletRenderer&) = delete;

    bool Initialize(int outputWidth, int outputHeight, const SoftwareRenderer& textureSource);
    bool RenderScene(const std::vector<const Mesh*>& meshes, const Camera& camera);
    bool PresentOverlay(const std::vector<uint32_t>& overlayPixels,
                        int overlayWidth, int overlayHeight);
    void Shutdown();

    uint64_t TrianglesSubmitted() const { return submitted_; }
    uint64_t TrianglesDrawn() const { return drawn_; }
    const char* FailureReason() const { return failureReason_; }

private:
    struct GpuVertex {
        float x, y, z;
        float u, v;
        float light;
    };

    static constexpr size_t kMaterialCount = static_cast<size_t>(Material::Count);

    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;
    int32_t pigletModule_ = -1;
    int width_ = 0;
    int height_ = 0;
    GLuint program_ = 0;
    GLuint vertexBuffer_ = 0;
    GLuint overlayTexture_ = 0;
    std::array<GLuint, kMaterialCount> materialTextures_{};
    GLint positionLocation_ = -1;
    GLint uvLocation_ = -1;
    GLint lightLocation_ = -1;
    GLint mvpLocation_ = -1;
    GLint viewLocation_ = -1;
    GLint textureLocation_ = -1;
    GLint opacityLocation_ = -1;
    std::vector<uint8_t> rgbaUpload_;
    std::vector<GpuVertex> vertices_;
    std::array<std::vector<GpuVertex>, kMaterialCount> batches_{};
    bool overlayTextureReady_ = false;
    uint64_t submitted_ = 0;
    uint64_t drawn_ = 0;
    char failureReason_[128]{};

    bool LoadPigletModule();
    bool CreateContext();
    bool CreateProgram();
    bool CreateTextures(const SoftwareRenderer& textureSource);
    bool UploadRgbaTexture(GLuint texture, int width, int height,
                           const uint32_t* pixels, bool allocate);
    void SetFailure(const char* message);
};

}  // namespace afterlife
