#include "piglet_renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#include <orbis/libkernel.h>
#include <orbis/Sysmodule.h>

namespace afterlife {
namespace {

using Matrix = std::array<float, 16>;
using SteadyClock = std::chrono::steady_clock;
constexpr GLenum kTimeElapsedExt = 0x88BF;
constexpr GLenum kQueryResultExt = 0x8866;
constexpr GLenum kQueryResultAvailableExt = 0x8867;
constexpr GLenum kGpuDisjointExt = 0x8FBB;

double MillisecondsSince(SteadyClock::time_point start) {
    return std::chrono::duration<double, std::milli>(SteadyClock::now() - start).count();
}

Matrix Identity() {
    Matrix value{};
    value[0] = value[5] = value[10] = value[15] = 1.0f;
    return value;
}

Matrix Multiply(const Matrix& a, const Matrix& b) {
    Matrix result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int k = 0; k < 4; ++k)
                result[column * 4 + row] += a[k * 4 + row] * b[column * 4 + k];
        }
    }
    return result;
}

Matrix ViewMatrix(const Camera& camera) {
    const Vec3 forward = Normalize(camera.forward);
    const Vec3 right = Normalize(Cross(forward, camera.up));
    const Vec3 up = Normalize(Cross(right, forward));
    Matrix view{};
    view[0] = right.x;      view[4] = right.y;      view[8] = right.z;
    view[1] = up.x;         view[5] = up.y;         view[9] = up.z;
    view[2] = -forward.x;   view[6] = -forward.y;   view[10] = -forward.z;
    view[12] = -Dot(right, camera.position);
    view[13] = -Dot(up, camera.position);
    view[14] = Dot(forward, camera.position);
    view[15] = 1.0f;
    return view;
}

Matrix Perspective(float fovDegrees, float aspect) {
    constexpr float nearPlane = 0.12f;
    constexpr float farPlane = 250.0f;
    const float f = 1.0f / tanf(DegreesToRadians(fovDegrees) * 0.5f);
    Matrix projection{};
    projection[0] = f / aspect;
    projection[5] = f;
    projection[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    projection[11] = -1.0f;
    projection[14] = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);
    return projection;
}

Matrix ScreenProjection(float width, float height) {
    Matrix projection{};
    projection[0] = 2.0f / width;
    projection[5] = -2.0f / height;
    projection[10] = -1.0f;
    projection[12] = -1.0f;
    projection[13] = 1.0f;
    projection[15] = 1.0f;
    return projection;
}

bool CompileShader(GLenum type, const char* source, GLuint& shader, char* log, size_t logSize) {
    shader = glCreateShader(type);
    if (!shader) {
        std::snprintf(log, logSize, "glCreateShader failed (0x%x)", glGetError());
        return false;
    }
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) return true;
    GLsizei length = 0;
    glGetShaderInfoLog(shader, static_cast<GLsizei>(logSize - 1), &length, log);
    if (length <= 0) std::snprintf(log, logSize, "GLSL compile failed (0x%x)", glGetError());
    return false;
}

constexpr const char* kVertexShader =
    "attribute vec3 a_position;\n"
    "attribute vec2 a_uv;\n"
    "attribute float a_light;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_view;\n"
    "varying vec2 v_uv;\n"
    "varying float v_light;\n"
    "varying float v_depth;\n"
    "void main() {\n"
    "  vec4 world = vec4(a_position, 1.0);\n"
    "  gl_Position = u_mvp * world;\n"
    "  v_uv = vec2(a_uv.x, 1.0 - a_uv.y);\n"
    "  v_light = a_light;\n"
    "  v_depth = -(u_view * world).z;\n"
    "}\n";

constexpr const char* kFragmentShader =
    "precision highp float;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_opacity;\n"
    "varying vec2 v_uv;\n"
    "varying float v_light;\n"
    "varying float v_depth;\n"
    "void main() {\n"
    "  vec4 texel = texture2D(u_texture, v_uv);\n"
    "  float light = clamp(v_light, 0.25, 1.28);\n"
    "  float fog = clamp((v_depth - 40.0) / 65.0, 0.0, 0.58);\n"
    "  vec3 fogColor = vec3(116.0, 139.0, 152.0) / 255.0;\n"
    "  gl_FragColor = vec4(mix(texel.rgb * light, fogColor, fog), texel.a * u_opacity);\n"
    "}\n";

}  // namespace

PigletRenderer::~PigletRenderer() { Shutdown(); }

void PigletRenderer::SetFailure(const char* message) {
    std::snprintf(failureReason_, sizeof(failureReason_), "%s", message ? message : "unknown failure");
    std::fprintf(stderr, "[Piglet renderer] %s\n", failureReason_);
}

bool PigletRenderer::LoadPigletModule() {
    const char* sandbox = sceKernelGetFsSandboxRandomWord();
    if (!sandbox || !*sandbox) {
        SetFailure("could not obtain the app sandbox module prefix");
        return false;
    }
    const std::string modulePath = std::string("/") + sandbox + "/common/lib/libScePigletv2VSH.sprx";
    int32_t moduleStartResult = 0;
    pigletModule_ = sceKernelLoadStartModule(modulePath.c_str(), 0, nullptr, 0, nullptr, &moduleStartResult);
    if (pigletModule_ < 0) {
        char message[128];
        std::snprintf(message, sizeof(message), "Piglet module load failed: 0x%x", pigletModule_);
        SetFailure(message);
        pigletModule_ = -1;
        return false;
    }
    return true;
}

bool PigletRenderer::CreateContext() {
    OrbisPglConfig config{};
    config.size = sizeof(config);
    config.flags = ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY;
    config.processOrder = 1;
    config.systemSharedMemorySize = 250ull * 1024ull * 1024ull;
    config.videoSharedMemorySize = 512ull * 1024ull * 1024ull;
    config.maxMappedFlexibleMemory = 170ull * 1024ull * 1024ull;
    config.drawCommandBufferSize = 1u * 1024u * 1024u;
    config.lcueResourceBufferSize = 1u * 1024u * 1024u;
    if (!scePigletSetConfigurationVSH(&config)) {
        SetFailure("scePigletSetConfigurationVSH failed");
        return false;
    }

    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display_ == EGL_NO_DISPLAY) {
        SetFailure("eglGetDisplay failed");
        return false;
    }
    EGLint major = 0, minor = 0;
    if (!eglInitialize(display_, &major, &minor)) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglInitialize failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }
    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglBindAPI failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }

    const EGLint configAttributes[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 0, EGL_SAMPLE_BUFFERS, 0, EGL_SAMPLES, 0,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE
    };
    EGLConfig eglConfig = nullptr;
    EGLint configCount = 0;
    if (!eglChooseConfig(display_, configAttributes, &eglConfig, 1, &configCount) || configCount < 1) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglChooseConfig failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }

    OrbisPglWindow window{0, static_cast<khronos_uint32_t>(width_),
                          static_cast<khronos_uint32_t>(height_)};
    const EGLint windowAttributes[] = {EGL_RENDER_BUFFER, EGL_BACK_BUFFER, EGL_NONE};
    surface_ = eglCreateWindowSurface(display_, eglConfig, &window, windowAttributes);
    if (surface_ == EGL_NO_SURFACE) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglCreateWindowSurface failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }

    const EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    context_ = eglCreateContext(display_, eglConfig, EGL_NO_CONTEXT, contextAttributes);
    if (context_ == EGL_NO_CONTEXT) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglCreateContext failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }
    if (!eglMakeCurrent(display_, surface_, surface_, context_)) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglMakeCurrent failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }
    eglSwapInterval(display_, 0);
    std::fprintf(stderr, "[Piglet renderer] EGL %d.%d; GL %s; %s\n", major, minor,
                 reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                 reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    return true;
}

bool PigletRenderer::CreateProgram() {
    GLuint vertexShader = 0, fragmentShader = 0;
    char log[sizeof(failureReason_)]{};
    if (!CompileShader(GL_VERTEX_SHADER, kVertexShader, vertexShader, log, sizeof(log))) {
        SetFailure(log);
        if (vertexShader) glDeleteShader(vertexShader);
        return false;
    }
    if (!CompileShader(GL_FRAGMENT_SHADER, kFragmentShader, fragmentShader, log, sizeof(log))) {
        SetFailure(log);
        glDeleteShader(vertexShader);
        if (fragmentShader) glDeleteShader(fragmentShader);
        return false;
    }

    program_ = glCreateProgram();
    if (!program_) {
        SetFailure("glCreateProgram failed");
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return false;
    }
    glAttachShader(program_, vertexShader);
    glAttachShader(program_, fragmentShader);
    glBindAttribLocation(program_, 0, "a_position");
    glBindAttribLocation(program_, 1, "a_uv");
    glBindAttribLocation(program_, 2, "a_light");
    glLinkProgram(program_);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        GLsizei length = 0;
        glGetProgramInfoLog(program_, sizeof(log) - 1, &length, log);
        if (length <= 0) std::snprintf(log, sizeof(log), "GLSL program link failed");
        SetFailure(log);
        return false;
    }

    positionLocation_ = glGetAttribLocation(program_, "a_position");
    uvLocation_ = glGetAttribLocation(program_, "a_uv");
    lightLocation_ = glGetAttribLocation(program_, "a_light");
    mvpLocation_ = glGetUniformLocation(program_, "u_mvp");
    viewLocation_ = glGetUniformLocation(program_, "u_view");
    textureLocation_ = glGetUniformLocation(program_, "u_texture");
    opacityLocation_ = glGetUniformLocation(program_, "u_opacity");
    if (positionLocation_ < 0 || uvLocation_ < 0 || lightLocation_ < 0 ||
        mvpLocation_ < 0 || viewLocation_ < 0 || textureLocation_ < 0 || opacityLocation_ < 0) {
        SetFailure("required GLSL attribute or uniform is unavailable");
        return false;
    }
    glGenBuffers(1, &vertexBuffer_);
    glGenTextures(1, &overlayTexture_);
    if (!vertexBuffer_ || !overlayTexture_) {
        SetFailure("could not allocate GPU vertex buffer or UI texture");
        return false;
    }
    glUseProgram(program_);
    glUniform1i(textureLocation_, 0);
    glUniform1f(opacityLocation_, 1.0f);
    return glGetError() == GL_NO_ERROR;
}

bool PigletRenderer::UploadRgbaTexture(GLuint texture, int width, int height,
                                       const uint32_t* pixels, bool allocate) {
    if (!texture || width <= 0 || height <= 0 || !pixels) return false;
    const size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    rgbaUpload_.resize(pixelCount * 4);
    for (size_t i = 0; i < pixelCount; ++i) {
        const uint32_t color = pixels[i];
        rgbaUpload_[i * 4 + 0] = static_cast<uint8_t>((color >> 16) & 0xffu);
        rgbaUpload_[i * 4 + 1] = static_cast<uint8_t>((color >> 8) & 0xffu);
        rgbaUpload_[i * 4 + 2] = static_cast<uint8_t>(color & 0xffu);
        rgbaUpload_[i * 4 + 3] = static_cast<uint8_t>((color >> 24) & 0xffu);
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (allocate) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, rgbaUpload_.data());
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height,
                        GL_RGBA, GL_UNSIGNED_BYTE, rgbaUpload_.data());
    }
    return glGetError() == GL_NO_ERROR;
}

bool PigletRenderer::CreateTextures(const SoftwareRenderer& textureSource) {
    for (size_t i = 0; i < kMaterialCount; ++i) {
        const Material material = static_cast<Material>(i);
        const uint32_t* pixels = textureSource.TexturePixels(material);
        const int width = textureSource.TextureWidth(material);
        const int height = textureSource.TextureHeight(material);
        if (!pixels || width < 1 || height < 1) {
            SetFailure("a game material texture was not loaded");
            return false;
        }
        glGenTextures(1, &materialTextures_[i]);
        if (!UploadRgbaTexture(materialTextures_[i], width, height, pixels, true)) {
            SetFailure("GPU material texture upload failed");
            return false;
        }
    }
    return true;
}

bool PigletRenderer::Initialize(int outputWidth, int outputHeight,
                                const SoftwareRenderer& textureSource) {
    Shutdown();
    width_ = outputWidth;
    height_ = outputHeight;
    failureReason_[0] = '\0';
    if (width_ < 1 || height_ < 1 || !LoadPigletModule() || !CreateContext() ||
        !CreateProgram() || !CreateTextures(textureSource)) {
        Shutdown();
        return false;
    }
    const char* extensions = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (extensions && std::strstr(extensions, "GL_EXT_disjoint_timer_query")) {
        genQueriesExt_ = reinterpret_cast<GenQueriesExt>(eglGetProcAddress("glGenQueriesEXT"));
        deleteQueriesExt_ = reinterpret_cast<DeleteQueriesExt>(eglGetProcAddress("glDeleteQueriesEXT"));
        beginQueryExt_ = reinterpret_cast<BeginQueryExt>(eglGetProcAddress("glBeginQueryEXT"));
        endQueryExt_ = reinterpret_cast<EndQueryExt>(eglGetProcAddress("glEndQueryEXT"));
        getQueryObjectivExt_ = reinterpret_cast<GetQueryObjectivExt>(eglGetProcAddress("glGetQueryObjectivEXT"));
        getQueryObjectui64vExt_ = reinterpret_cast<GetQueryObjectui64vExt>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
        if (genQueriesExt_ && deleteQueriesExt_ && beginQueryExt_ && endQueryExt_ &&
            getQueryObjectivExt_ && getQueryObjectui64vExt_) {
            genQueriesExt_(static_cast<GLsizei>(gpuQueries_.size()), gpuQueries_.data());
            gpuTimerAvailable_ = std::all_of(gpuQueries_.begin(), gpuQueries_.end(),
                                               [](GLuint query) { return query != 0; });
        }
    }
    return true;
}

bool PigletRenderer::CacheStaticMeshes(const std::vector<const Mesh*>& meshes) {
    if (context_ == EGL_NO_CONTEXT || !meshes.size()) {
        SetFailure("static scene cache requested before Piglet initialization or with no meshes");
        return false;
    }
    if (staticVertexBuffer_) {
        glDeleteBuffers(1, &staticVertexBuffer_);
        staticVertexBuffer_ = 0;
    }
    staticCacheReady_ = false;
    staticCacheBytes_ = 0;
    staticMeshRanges_.clear();
    const auto started = SteadyClock::now();
    std::vector<GpuVertex> packed;
    staticTriangleCount_ = 0;
    for (const Mesh* mesh : meshes) {
        if (!mesh || !mesh->staticGeometry) continue;
        std::array<std::vector<GpuVertex>, kMaterialCount> batches;
        StaticMeshRange range;
        for (const Triangle& triangle : mesh->triangles) {
            const size_t material = static_cast<size_t>(triangle.material);
            if (material >= kMaterialCount) continue;
            for (const Vertex& vertex : triangle.v)
                batches[material].push_back({vertex.position.x, vertex.position.y, vertex.position.z,
                                             vertex.uv.x, vertex.uv.y, vertex.light});
            ++range.triangleCount;
        }
        for (size_t material = 0; material < kMaterialCount; ++material) {
            range.first[material] = static_cast<GLint>(packed.size());
            range.count[material] = static_cast<GLsizei>(batches[material].size());
            packed.insert(packed.end(), batches[material].begin(), batches[material].end());
        }
        if (range.triangleCount > 0) {
            staticTriangleCount_ += range.triangleCount;
            staticMeshRanges_.emplace(mesh, range);
        }
    }
    if (packed.empty()) {
        SetFailure("static scene cache contains no triangles");
        return false;
    }
    glGenBuffers(1, &staticVertexBuffer_);
    if (!staticVertexBuffer_) {
        SetFailure("could not allocate static city VBO");
        return false;
    }
    glBindBuffer(GL_ARRAY_BUFFER, staticVertexBuffer_);
    staticCacheBytes_ = packed.size() * sizeof(GpuVertex);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(staticCacheBytes_),
                 packed.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (glGetError() != GL_NO_ERROR) {
        SetFailure("static city VBO upload failed");
        return false;
    }
    staticCacheReady_ = true;
    staticUploadMs_ = MillisecondsSince(started);
    return true;
}

bool PigletRenderer::RenderScene(const std::vector<const Mesh*>& meshes, const Camera& camera,
                                 bool drawStaticWorld) {
    submitted_ = 0;
    drawn_ = 0;
    drawCalls_ = 0;
    dynamicUploadBytes_ = 0;
    if (context_ == EGL_NO_CONTEXT || surface_ == EGL_NO_SURFACE || !staticCacheReady_) return false;
    if (gpuTimerAvailable_) {
        for (size_t i = 0; i < gpuQueries_.size(); ++i) {
            if (!gpuQueryPending_[i]) continue;
            GLint available = 0;
            getQueryObjectivExt_(gpuQueries_[i], kQueryResultAvailableExt, &available);
            if (available != 0) {
                GLint disjoint = 0;
                glGetIntegerv(kGpuDisjointExt, &disjoint);
                if (disjoint == 0) {
                    uint64_t nanoseconds = 0;
                    getQueryObjectui64vExt_(gpuQueries_[i], kQueryResultExt, &nanoseconds);
                    lastGpuMs_ = static_cast<double>(nanoseconds) / 1000000.0;
                    gpuTimeValid_ = true;
                } else {
                    gpuTimeValid_ = false;
                }
                gpuQueryPending_[i] = false;
            }
        }
    }

    const auto batchStarted = SteadyClock::now();
    constexpr size_t stride = sizeof(GpuVertex);
    for (std::vector<GpuVertex>& batch : batches_) batch.clear();
    uint64_t dynamicSubmitted = 0;
    uint64_t dynamicDrawn = 0;
    uint64_t visibleStaticTriangles = 0;
    std::vector<const StaticMeshRange*> visibleStaticRanges;
    if (drawStaticWorld) visibleStaticRanges.reserve(meshes.size());
    for (const Mesh* mesh : meshes) {
        if (!mesh) continue;
        if (mesh->staticGeometry) {
            if (drawStaticWorld) {
                const auto cached = staticMeshRanges_.find(mesh);
                if (cached != staticMeshRanges_.end()) {
                    visibleStaticRanges.push_back(&cached->second);
                    visibleStaticTriangles += cached->second.triangleCount;
                }
            }
            continue;
        }
        if (!MeshInCameraFrustum(*mesh, camera, width_, height_)) continue;
        for (const Triangle& triangle : mesh->triangles) {
            ++dynamicSubmitted;
            if (!mesh->twoSided && Dot(triangle.normal, camera.position - triangle.center) <= 0.0f)
                continue;
            const size_t material = static_cast<size_t>(triangle.material);
            if (material >= kMaterialCount) continue;
            for (const Vertex& vertex : triangle.v)
                batches_[material].push_back({vertex.position.x, vertex.position.y, vertex.position.z,
                                             vertex.uv.x, vertex.uv.y, vertex.light});
            ++dynamicDrawn;
        }
    }
    dynamicBatchMs_ = MillisecondsSince(batchStarted);

    vertices_.clear();
    std::array<GLint, kMaterialCount> first{};
    std::array<GLsizei, kMaterialCount> count{};
    for (size_t material = 0; material < kMaterialCount; ++material) {
        first[material] = static_cast<GLint>(vertices_.size());
        count[material] = static_cast<GLsizei>(batches_[material].size());
        vertices_.insert(vertices_.end(), batches_[material].begin(), batches_[material].end());
    }
    dynamicUploadBytes_ = vertices_.size() * stride;
    submitted_ = dynamicSubmitted + visibleStaticTriangles;
    drawn_ = dynamicDrawn + visibleStaticTriangles;

    const auto submitStarted = SteadyClock::now();
    glViewport(0, 0, width_, height_);
    glClearColor(117.0f / 255.0f, 143.0f / 255.0f, 160.0f / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glUseProgram(program_);

    const Matrix view = ViewMatrix(camera);
    const Matrix projection = Perspective(camera.verticalFov,
                                            static_cast<float>(width_) / static_cast<float>(height_));
    const Matrix mvp = Multiply(projection, view);
    glUniformMatrix4fv(viewLocation_, 1, GL_FALSE, view.data());
    glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, mvp.data());

    if (dynamicUploadBytes_ > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(dynamicUploadBytes_),
                     vertices_.data(), GL_STREAM_DRAW);
    }
    glEnableVertexAttribArray(static_cast<GLuint>(positionLocation_));
    glEnableVertexAttribArray(static_cast<GLuint>(uvLocation_));
    glEnableVertexAttribArray(static_cast<GLuint>(lightLocation_));
    auto bindLayout = [&](GLuint buffer) {
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glVertexAttribPointer(static_cast<GLuint>(positionLocation_), 3, GL_FLOAT, GL_FALSE,
                              static_cast<GLsizei>(stride), reinterpret_cast<const void*>(offsetof(GpuVertex, x)));
        glVertexAttribPointer(static_cast<GLuint>(uvLocation_), 2, GL_FLOAT, GL_FALSE,
                              static_cast<GLsizei>(stride), reinterpret_cast<const void*>(offsetof(GpuVertex, u)));
        glVertexAttribPointer(static_cast<GLuint>(lightLocation_), 1, GL_FLOAT, GL_FALSE,
                              static_cast<GLsizei>(stride), reinterpret_cast<const void*>(offsetof(GpuVertex, light)));
    };
    const size_t glassMaterial = static_cast<size_t>(Material::Glass);
    auto drawOpaque = [&](GLuint buffer, const std::array<GLint, kMaterialCount>& starts,
                          const std::array<GLsizei, kMaterialCount>& counts) {
        bool hasOpaque = false;
        for (size_t material = 0; material < kMaterialCount; ++material)
            hasOpaque |= material != glassMaterial && counts[material] > 0;
        if (!hasOpaque) return;
        bindLayout(buffer);
        for (size_t material = 0; material < kMaterialCount; ++material) {
            if (material == glassMaterial || counts[material] == 0) continue;
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, materialTextures_[material]);
            glDrawArrays(GL_TRIANGLES, starts[material], counts[material]);
            ++drawCalls_;
        }
    };
    auto drawGlass = [&](GLuint buffer, const std::array<GLint, kMaterialCount>& starts,
                         const std::array<GLsizei, kMaterialCount>& counts) {
        if (counts[glassMaterial] == 0) return;
        bindLayout(buffer);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, materialTextures_[glassMaterial]);
        glDrawArrays(GL_TRIANGLES, starts[glassMaterial], counts[glassMaterial]);
        ++drawCalls_;
    };

    bool visibleStaticGlass = false;
    int querySlot = -1;
    if (gpuTimerAvailable_) {
        for (size_t offset = 0; offset < gpuQueries_.size(); ++offset) {
            const size_t candidate = (gpuQueryCursor_ + offset) % gpuQueries_.size();
            if (!gpuQueryPending_[candidate]) {
                querySlot = static_cast<int>(candidate);
                gpuQueryCursor_ = (candidate + 1) % gpuQueries_.size();
                beginQueryExt_(kTimeElapsedExt, gpuQueries_[candidate]);
                break;
            }
        }
    }
    glUniform1f(opacityLocation_, 1.0f);
    if (drawStaticWorld) {
        for (const StaticMeshRange* range : visibleStaticRanges) {
            drawOpaque(staticVertexBuffer_, range->first, range->count);
            visibleStaticGlass |= range->count[glassMaterial] > 0;
        }
    }
    if (dynamicUploadBytes_ > 0) drawOpaque(vertexBuffer_, first, count);
    if (visibleStaticGlass || count[glassMaterial] > 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glUniform1f(opacityLocation_, 0.38f);
        if (drawStaticWorld) {
            for (const StaticMeshRange* range : visibleStaticRanges)
                drawGlass(staticVertexBuffer_, range->first, range->count);
        }
        if (dynamicUploadBytes_ > 0) drawGlass(vertexBuffer_, first, count);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUniform1f(opacityLocation_, 1.0f);
    }
    if (querySlot >= 0) {
        endQueryExt_(kTimeElapsedExt);
        gpuQueryPending_[static_cast<size_t>(querySlot)] = true;
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glSubmitMs_ = MillisecondsSince(submitStarted);

    if (glGetError() != GL_NO_ERROR) {
        SetFailure("OpenGL ES scene draw returned an error");
        return false;
    }
    return true;
}

bool PigletRenderer::PresentOverlay(const std::vector<uint32_t>& overlayPixels,
                                   int overlayWidth, int overlayHeight) {
    if (context_ == EGL_NO_CONTEXT || surface_ == EGL_NO_SURFACE) return false;
    if (overlayWidth > 0 && overlayHeight > 0 &&
        overlayPixels.size() >= static_cast<size_t>(overlayWidth) * overlayHeight) {
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUniform1f(opacityLocation_, 1.0f);
        const size_t pixelCount = static_cast<size_t>(overlayWidth) * overlayHeight;
        const size_t overlayBytes = pixelCount * sizeof(uint32_t);
        const bool dimensionsChanged = overlayWidth != overlayWidth_ || overlayHeight != overlayHeight_;
        const bool pixelsChanged = !overlayTextureReady_ || dimensionsChanged ||
            overlayCache_.size() != pixelCount ||
            std::memcmp(overlayCache_.data(), overlayPixels.data(), overlayBytes) != 0;
        overlayUploadBytes_ = 0;
        overlayUploadMs_ = 0.0;
        if (pixelsChanged) {
            const auto uploadStarted = SteadyClock::now();
            if (!UploadRgbaTexture(overlayTexture_, overlayWidth, overlayHeight,
                                   overlayPixels.data(), !overlayTextureReady_ || dimensionsChanged)) {
                SetFailure("UI overlay texture update failed");
                return false;
            }
            overlayCache_.assign(overlayPixels.begin(), overlayPixels.begin() + pixelCount);
            overlayTextureReady_ = true;
            overlayWidth_ = overlayWidth;
            overlayHeight_ = overlayHeight;
            overlayUploadBytes_ = overlayBytes;
            overlayUploadMs_ = MillisecondsSince(uploadStarted);
        }
        const GpuVertex overlay[] = {
            {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f},
            {static_cast<float>(width_), 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
            {0.0f, static_cast<float>(height_), 0.0f, 0.0f, 0.0f, 1.0f},
            {0.0f, static_cast<float>(height_), 0.0f, 0.0f, 0.0f, 1.0f},
            {static_cast<float>(width_), 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
            {static_cast<float>(width_), static_cast<float>(height_), 0.0f, 1.0f, 0.0f, 1.0f}
        };
        glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(overlay), overlay, GL_STREAM_DRAW);
        const Matrix identity = Identity();
        const Matrix screen = ScreenProjection(static_cast<float>(width_), static_cast<float>(height_));
        glUniformMatrix4fv(viewLocation_, 1, GL_FALSE, identity.data());
        glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, screen.data());
        glBindTexture(GL_TEXTURE_2D, overlayTexture_);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDisable(GL_BLEND);
    }

    if (glGetError() != GL_NO_ERROR) {
        SetFailure("OpenGL ES overlay draw returned an error");
        return false;
    }
    if (!eglSwapBuffers(display_, surface_)) {
        char message[128];
        std::snprintf(message, sizeof(message), "eglSwapBuffers failed: 0x%x", eglGetError());
        SetFailure(message);
        return false;
    }
    return true;
}

void PigletRenderer::Shutdown() {
    if (display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT && surface_ != EGL_NO_SURFACE)
        eglMakeCurrent(display_, surface_, surface_, context_);
    if (context_ != EGL_NO_CONTEXT) {
        if (program_) glDeleteProgram(program_);
        if (vertexBuffer_) glDeleteBuffers(1, &vertexBuffer_);
        if (staticVertexBuffer_) glDeleteBuffers(1, &staticVertexBuffer_);
        if (gpuTimerAvailable_ && deleteQueriesExt_)
            deleteQueriesExt_(static_cast<GLsizei>(gpuQueries_.size()), gpuQueries_.data());
        if (overlayTexture_) glDeleteTextures(1, &overlayTexture_);
        if (std::any_of(materialTextures_.begin(), materialTextures_.end(),
                        [](GLuint texture) { return texture != 0; }))
            glDeleteTextures(static_cast<GLsizei>(materialTextures_.size()), materialTextures_.data());
    }
    program_ = 0;
    vertexBuffer_ = 0;
    staticVertexBuffer_ = 0;
    overlayTexture_ = 0;
    materialTextures_.fill(0);
    staticMeshRanges_.clear();
    overlayCache_.clear();
    overlayWidth_ = 0;
    overlayHeight_ = 0;
    overlayTextureReady_ = false;
    staticCacheReady_ = false;
    staticCacheBytes_ = 0;
    staticTriangleCount_ = 0;
    dynamicUploadBytes_ = 0;
    overlayUploadBytes_ = 0;
    drawCalls_ = 0;
    staticUploadMs_ = 0.0;
    dynamicBatchMs_ = 0.0;
    glSubmitMs_ = 0.0;
    overlayUploadMs_ = 0.0;
    gpuQueries_.fill(0);
    gpuQueryPending_.fill(false);
    genQueriesExt_ = nullptr;
    deleteQueriesExt_ = nullptr;
    beginQueryExt_ = nullptr;
    endQueryExt_ = nullptr;
    getQueryObjectivExt_ = nullptr;
    getQueryObjectui64vExt_ = nullptr;
    gpuQueryCursor_ = 0;
    gpuTimerAvailable_ = false;
    gpuTimeValid_ = false;
    lastGpuMs_ = 0.0;
    if (display_ != EGL_NO_DISPLAY) {
        if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
        if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
        eglTerminate(display_);
    }
    surface_ = EGL_NO_SURFACE;
    context_ = EGL_NO_CONTEXT;
    display_ = EGL_NO_DISPLAY;
    if (pigletModule_ >= 0) {
        int32_t moduleStopResult = 0;
        sceKernelStopUnloadModule(pigletModule_, 0, nullptr, 0, nullptr, &moduleStopResult);
        pigletModule_ = -1;
    }
}

}  // namespace afterlife
