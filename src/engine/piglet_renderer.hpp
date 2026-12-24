#pragma once

#include "software_renderer.hpp"

#include <array>
#include <cstdint>
#include <unordered_map>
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
    bool CacheStaticMeshes(const std::vector<const Mesh*>& meshes);
    bool RenderScene(const std::vector<const Mesh*>& meshes, const Camera& camera,
                     bool drawStaticWorld);
    bool PresentOverlay(const std::vector<uint32_t>& overlayPixels,
                        int overlayWidth, int overlayHeight);
    void Shutdown();

    uint64_t TrianglesSubmitted() const { return submitted_; }
    uint64_t TrianglesDrawn() const { return drawn_; }
    uint64_t StaticCacheBytes() const { return staticCacheBytes_; }
    uint64_t DynamicUploadBytes() const { return dynamicUploadBytes_; }
    uint64_t OverlayUploadBytes() const { return overlayUploadBytes_; }
    uint32_t DrawCalls() const { return drawCalls_; }
    double StaticUploadMs() const { return staticUploadMs_; }
    double DynamicBatchMs() const { return dynamicBatchMs_; }
    double GlSubmitMs() const { return glSubmitMs_; }
    double OverlayUploadMs() const { return overlayUploadMs_; }
    bool GpuTimerAvailable() const { return gpuTimerAvailable_; }
    bool GpuTimeValid() const { return gpuTimeValid_; }
    double LastGpuMs() const { return lastGpuMs_; }
    const char* FailureReason() const { return failureReason_; }

private:
    struct GpuVertex {
        float x, y, z;
        float u, v;
        float light;
    };
    using GenQueriesExt = void (*)(GLsizei, GLuint*);
    using DeleteQueriesExt = void (*)(GLsizei, const GLuint*);
    using BeginQueryExt = void (*)(GLenum, GLuint);
    using EndQueryExt = void (*)(GLenum);
    using GetQueryObjectivExt = void (*)(GLuint, GLenum, GLint*);
    using GetQueryObjectui64vExt = void (*)(GLuint, GLenum, uint64_t*);

    static constexpr size_t kMaterialCount = static_cast<size_t>(Material::Count);
    static constexpr size_t kGpuQueryCount = 3;
    struct StaticMeshRange {
        std::array<GLint, kMaterialCount> first{};
        std::array<GLsizei, kMaterialCount> count{};
        uint64_t triangleCount = 0;
    };

    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;
    int32_t pigletModule_ = -1;
    int width_ = 0;
    int height_ = 0;
    GLuint program_ = 0;
    GLuint vertexBuffer_ = 0;
    GLuint staticVertexBuffer_ = 0;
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
    std::unordered_map<const Mesh*, StaticMeshRange> staticMeshRanges_;
    std::vector<uint32_t> overlayCache_;
    bool overlayTextureReady_ = false;
    int overlayWidth_ = 0;
    int overlayHeight_ = 0;
    bool staticCacheReady_ = false;
    uint64_t staticCacheBytes_ = 0;
    uint64_t staticTriangleCount_ = 0;
    uint64_t dynamicUploadBytes_ = 0;
    uint64_t overlayUploadBytes_ = 0;
    uint32_t drawCalls_ = 0;
    double staticUploadMs_ = 0.0;
    double dynamicBatchMs_ = 0.0;
    double glSubmitMs_ = 0.0;
    double overlayUploadMs_ = 0.0;
    std::array<GLuint, kGpuQueryCount> gpuQueries_{};
    std::array<bool, kGpuQueryCount> gpuQueryPending_{};
    GenQueriesExt genQueriesExt_ = nullptr;
    DeleteQueriesExt deleteQueriesExt_ = nullptr;
    BeginQueryExt beginQueryExt_ = nullptr;
    EndQueryExt endQueryExt_ = nullptr;
    GetQueryObjectivExt getQueryObjectivExt_ = nullptr;
    GetQueryObjectui64vExt getQueryObjectui64vExt_ = nullptr;
    size_t gpuQueryCursor_ = 0;
    bool gpuTimerAvailable_ = false;
    bool gpuTimeValid_ = false;
    double lastGpuMs_ = 0.0;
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
