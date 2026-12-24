#include "engine/software_renderer.hpp"
#include "world/city_world.hpp"
#include "world/vehicle_system.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;

struct Samples {
    std::vector<double> update;
    std::vector<double> mesh;
    std::vector<double> render;
    std::vector<double> total;
};

double ElapsedMs(Clock::time_point start, Clock::time_point end) {
    return Milliseconds(end - start).count();
}

double Percentile(std::vector<double> values, double percentile) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const size_t index = static_cast<size_t>(percentile * (values.size() - 1));
    return values[index];
}

double Average(const std::vector<double>& values) {
    double sum = 0.0;
    for (double value : values) sum += value;
    return values.empty() ? 0.0 : sum / values.size();
}

void DumpPpm(const char* prefix, const char* scenario, const std::vector<uint32_t>& pixels,
             int width, int height) {
    if (!prefix || !*prefix) return;
    const std::string path = std::string(prefix) + scenario + ".ppm";
    std::ofstream output(path, std::ios::binary);
    output << "P6\n" << width << " " << height << "\n255\n";
    for (uint32_t pixel : pixels) {
        const char rgb[3] = {static_cast<char>((pixel >> 16) & 0xffu),
                             static_cast<char>((pixel >> 8) & 0xffu),
                             static_cast<char>(pixel & 0xffu)};
        output.write(rgb, sizeof(rgb));
    }
}

void PrintScenario(const char* name, const Samples& samples, const afterlife::SoftwareRenderer& renderer,
                   int frameCount) {
    uint64_t imageHash = 1469598103934665603ull;
    for (uint32_t pixel : renderer.Pixels()) {
        imageHash ^= pixel;
        imageHash *= 1099511628211ull;
    }
    DumpPpm(std::getenv("AFTERLIFE_BENCH_DUMP"), name, renderer.Pixels(), renderer.Width(), renderer.Height());
    std::printf("scenario=%s frames=%d resolution=%dx%d image_hash=%llu triangles=%llu rasterized=%llu "
                "update_avg_ms=%.3f mesh_avg_ms=%.3f software_render_avg_ms=%.3f total_avg_ms=%.3f "
                "total_p50_ms=%.3f total_p95_ms=%.3f approx_fps=%.2f\n",
                name, frameCount, renderer.Width(), renderer.Height(),
                static_cast<unsigned long long>(imageHash),
                static_cast<unsigned long long>(renderer.TrianglesSubmitted()),
                static_cast<unsigned long long>(renderer.TrianglesRasterized()),
                Average(samples.update), Average(samples.mesh), Average(samples.render),
                Average(samples.total), Percentile(samples.total, 0.50),
                Percentile(samples.total, 0.95),
                1000.0 / std::max(0.001, Average(samples.total)));
}

void RunScenario(const char* name, bool run, bool rotateCamera) {
    using namespace afterlife;
    CityWorld world;
    Player player;
    VehicleSystem vehicles;
    SoftwareRenderer renderer(640, 360);
    if (!renderer.LoadTextures("assets/textures")) {
        std::fprintf(stderr, "Could not load assets/textures for benchmark\n");
        std::exit(2);
    }
    if (std::string(name) == "walk") {
        const size_t framebufferBytes = static_cast<size_t>(renderer.Width()) * renderer.Height() *
                                        (sizeof(uint32_t) + sizeof(float));
        std::printf("memory_estimate static_world_triangles=%zu static_world_geometry_bytes=%zu "
                    "vehicle_geometry_bytes=%zu cpu_textures_bytes=%zu software_framebuffer_bytes=%zu\n",
                    world.StaticTriangleCount(), world.GeometryStorageBytes(), vehicles.GeometryStorageBytes(),
                    renderer.TextureBytes(), framebufferBytes);
    }
    Samples samples;
    constexpr int warmupFrames = 60;
    constexpr int measuredFrames = 300;
    float yaw = 0.0f;
    float smoothX = player.position.x;
    float smoothZ = player.position.z;
    Mesh playerMesh;
    for (int frame = 0; frame < warmupFrames + measuredFrames; ++frame) {
        const auto frameStart = Clock::now();
        const auto updateStart = Clock::now();
        const float dt = 1.0f / 30.0f;
        if (rotateCamera) yaw += dt * 1.9f;
        const Vec3 movement = CameraRelativeMove(yaw, 0.0f, 1.0f);
        player.speed = run ? 4.25f : 2.35f;
        world.MovePlayer(player, movement * (player.speed * dt));
        player.yaw = YawFromDirection(movement.x, movement.z);
        player.gait += dt * (run ? 10.5f : 7.0f);
        const float follow = 1.0f - expf(-7.5f * dt);
        smoothX = Lerp(smoothX, player.position.x, follow);
        smoothZ = Lerp(smoothZ, player.position.z, follow);
        const Camera camera = FollowCamera(player, yaw, 0.12f, smoothX, smoothZ);
        const auto updateEnd = Clock::now();

        const auto meshStart = Clock::now();
        std::vector<const Mesh*> meshes = world.VisibleMeshes(camera.position, camera.forward);
        world.BuildPlayerMesh(player, playerMesh);
        meshes.push_back(&playerMesh);
        for (size_t i = 0; i < 2; ++i)
            if (DistanceSquared(vehicles.GetVehicle(i).position, camera.position) < 125.0f * 125.0f)
                meshes.push_back(&vehicles.GetMesh(i));
        const auto meshEnd = Clock::now();

        const auto renderStart = Clock::now();
        renderer.Render(meshes, camera);
        const auto renderEnd = Clock::now();
        if (frame >= warmupFrames) {
            samples.update.push_back(ElapsedMs(updateStart, updateEnd));
            samples.mesh.push_back(ElapsedMs(meshStart, meshEnd));
            samples.render.push_back(ElapsedMs(renderStart, renderEnd));
            samples.total.push_back(ElapsedMs(frameStart, renderEnd));
        }
    }
    PrintScenario(name, samples, renderer, measuredFrames);
}

void RunParkedVehicleScenario(const char* name, bool drawVehicles) {
    using namespace afterlife;
    CityWorld world;
    Player player;
    VehicleSystem vehicles;
    SoftwareRenderer renderer(640, 360);
    if (!renderer.LoadTextures("assets/textures")) std::exit(2);
    Samples samples;
    constexpr int warmupFrames = 60;
    constexpr int measuredFrames = 300;
    const Camera camera = FollowCamera(player, 0.0f, 0.12f, player.position.x, player.position.z);
    Mesh playerMesh;
    for (int frame = 0; frame < warmupFrames + measuredFrames; ++frame) {
        const auto frameStart = Clock::now();
        const auto meshStart = Clock::now();
        std::vector<const Mesh*> meshes = world.VisibleMeshes(camera.position, camera.forward);
        world.BuildPlayerMesh(player, playerMesh);
        meshes.push_back(&playerMesh);
        if (drawVehicles) {
            meshes.push_back(&vehicles.GetMesh(0));
            meshes.push_back(&vehicles.GetMesh(1));
        }
        const auto meshEnd = Clock::now();
        const auto renderStart = Clock::now();
        renderer.Render(meshes, camera);
        const auto renderEnd = Clock::now();
        if (frame >= warmupFrames) {
            samples.update.push_back(0.0);
            samples.mesh.push_back(ElapsedMs(meshStart, meshEnd));
            samples.render.push_back(ElapsedMs(renderStart, renderEnd));
            samples.total.push_back(ElapsedMs(frameStart, renderEnd));
        }
    }
    PrintScenario(name, samples, renderer, measuredFrames);
}

void RunVehicleScenario(const char* name, bool motorcycle, bool turnCamera) {
    using namespace afterlife;
    CityWorld world;
    Player player;
    VehicleSystem vehicles;
    const size_t index = motorcycle ? 1u : 0u;
    player.position = vehicles.GetVehicle(index).position + Vec3{0.0f, 0.0f, 2.7f};
    if (!vehicles.TryEnterNearest(player, world)) {
        std::fprintf(stderr, "Could not enter benchmark vehicle %s\n", name);
        std::exit(3);
    }
    SoftwareRenderer renderer(640, 360);
    if (!renderer.LoadTextures("assets/textures")) std::exit(2);
    Samples samples;
    constexpr int warmupFrames = 60;
    constexpr int measuredFrames = 300;
    float cameraYaw = vehicles.GetVehicle(index).yaw;
    float cameraOrbit = 0.0f;
    float cameraPitch = 0.12f;
    float smoothX = player.position.x;
    float smoothZ = player.position.z;
    Mesh playerMesh;
    for (int frame = 0; frame < warmupFrames + measuredFrames; ++frame) {
        const auto frameStart = Clock::now();
        const auto updateStart = Clock::now();
        const float dt = 1.0f / 30.0f;
        const float steering = turnCamera ? 0.22f : 0.0f;
        vehicles.Update(world, player, 1.0f, steering, false, dt);
        if (turnCamera) cameraOrbit += dt * 1.1f;
        const float targetYaw = vehicles.GetVehicle(index).yaw + cameraOrbit;
        cameraYaw += atan2f(sinf(targetYaw - cameraYaw), cosf(targetYaw - cameraYaw)) *
                     (1.0f - expf(-5.0f * dt));
        const float follow = 1.0f - expf(-7.5f * dt);
        smoothX = Lerp(smoothX, player.position.x, follow);
        smoothZ = Lerp(smoothZ, player.position.z, follow);
        const auto updateEnd = Clock::now();

        const auto meshStart = Clock::now();
        const Camera camera = FollowCamera(player, cameraYaw, cameraPitch, smoothX, smoothZ);
        std::vector<const Mesh*> meshes = world.VisibleMeshes(camera.position, camera.forward);
        const Vehicle& vehicle = vehicles.GetVehicle(index);
        Player renderPlayer = player;
        renderPlayer.yaw = vehicle.yaw;
        const PlayerPose pose = motorcycle ? PlayerPose::MotorcycleRider : PlayerPose::CarDriver;
        renderPlayer.position = vehicle.position + RotateByGameYaw(
            motorcycle ? Vec3{0.0f, 0.12f, 0.04f} : Vec3{-0.30f, 0.0f, -0.02f}, vehicle.yaw);
        world.BuildPlayerMesh(renderPlayer, playerMesh, pose);
        meshes.push_back(&playerMesh);
        for (size_t i = 0; i < 2; ++i)
            if (DistanceSquared(vehicles.GetVehicle(i).position, camera.position) < 125.0f * 125.0f)
                meshes.push_back(&vehicles.GetMesh(i));
        const auto meshEnd = Clock::now();

        const auto renderStart = Clock::now();
        renderer.Render(meshes, camera);
        const auto renderEnd = Clock::now();
        if (frame >= warmupFrames) {
            samples.update.push_back(ElapsedMs(updateStart, updateEnd));
            samples.mesh.push_back(ElapsedMs(meshStart, meshEnd));
            samples.render.push_back(ElapsedMs(renderStart, renderEnd));
            samples.total.push_back(ElapsedMs(frameStart, renderEnd));
        }
    }
    PrintScenario(name, samples, renderer, measuredFrames);
}
}  // namespace

int main() {
    RunScenario("walk", false, false);
    RunScenario("run", true, false);
    RunScenario("camera-turn", false, true);
    RunParkedVehicleScenario("on-foot-no-vehicles", false);
    RunParkedVehicleScenario("on-foot-with-vehicles", true);
    RunVehicleScenario("car-drive", false, false);
    RunVehicleScenario("car-steer-camera", false, true);
    RunVehicleScenario("motorcycle-drive", true, true);
    return 0;
}
