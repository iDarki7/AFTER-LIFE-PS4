#include "vehicle_system.hpp"

#include <algorithm>
#include <cmath>

namespace afterlife {
namespace {

Vec3 TransformPoint(Vec3 local, const Vehicle& vehicle) {
    return vehicle.position + RotateByGameYaw(local, vehicle.yaw);
}

void AddTriangle(Mesh& mesh, const Vehicle& vehicle, Vec3 a, Vec3 b, Vec3 c,
                 Vec2 uvA, Vec2 uvB, Vec2 uvC, Material material) {
    Triangle triangle;
    triangle.v[0] = {TransformPoint(a, vehicle), uvA, 1.0f};
    triangle.v[1] = {TransformPoint(b, vehicle), uvB, 1.0f};
    triangle.v[2] = {TransformPoint(c, vehicle), uvC, 1.0f};
    triangle.center = (triangle.v[0].position + triangle.v[1].position + triangle.v[2].position) / 3.0f;
    triangle.normal = Cross(triangle.v[1].position - triangle.v[0].position,
                            triangle.v[2].position - triangle.v[0].position);
    const Vec3 normal = Normalize(triangle.normal);
    const Vec3 sun = Normalize({-0.42f, 0.88f, 0.26f});
    const float light = Clamp(0.58f + std::max(0.0f, Dot(normal, sun)) * 0.48f, 0.48f, 1.08f);
    for (Vertex& vertex : triangle.v) vertex.light = light;
    triangle.material = material;
    mesh.triangles.push_back(triangle);
}

void Quad(Mesh& mesh, const Vehicle& vehicle, Vec3 a, Vec3 b, Vec3 c, Vec3 d,
          Material material, float repeat = 1.0f) {
    AddTriangle(mesh, vehicle, a, b, c, {0.0f, 0.0f}, {0.0f, repeat}, {repeat, repeat}, material);
    AddTriangle(mesh, vehicle, a, c, d, {0.0f, 0.0f}, {repeat, repeat}, {repeat, 0.0f}, material);
}

void Box(Mesh& mesh, const Vehicle& vehicle, Vec3 lo, Vec3 hi, Material material) {
    const Vec3 p000{lo.x, lo.y, lo.z}, p001{lo.x, lo.y, hi.z};
    const Vec3 p010{lo.x, hi.y, lo.z}, p011{lo.x, hi.y, hi.z};
    const Vec3 p100{hi.x, lo.y, lo.z}, p101{hi.x, lo.y, hi.z};
    const Vec3 p110{hi.x, hi.y, lo.z}, p111{hi.x, hi.y, hi.z};
    Quad(mesh, vehicle, p000, p010, p110, p100, material);
    Quad(mesh, vehicle, p101, p111, p011, p001, material);
    Quad(mesh, vehicle, p001, p011, p010, p000, material);
    Quad(mesh, vehicle, p100, p110, p111, p101, material);
    Quad(mesh, vehicle, p010, p011, p111, p110, material);
    Quad(mesh, vehicle, p001, p000, p100, p101, material);
}

void Wheel(Mesh& mesh, const Vehicle& vehicle, Vec3 center, float radius,
           float width, float spin, float steer = 0.0f) {
    constexpr int sides = 6;
    const float halfWidth = width * 0.5f;
    auto point = [&](float x, float angle) {
        Vec3 radial{0.0f, radius * cosf(angle + spin), radius * sinf(angle + spin)};
        return center + Vec3{x, 0.0f, 0.0f} + RotateByGameYaw(radial, steer);
    };
    for (int side = 0; side < sides; ++side) {
        const float a0 = 2.0f * kPi * side / sides;
        const float a1 = 2.0f * kPi * (side + 1) / sides;
        Quad(mesh, vehicle, point(-halfWidth, a0), point(-halfWidth, a1),
             point(halfWidth, a1), point(halfWidth, a0), Material::Shoes, 0.25f);
        AddTriangle(mesh, vehicle, point(-halfWidth, 0.0f), point(-halfWidth, a1),
                    point(-halfWidth, a0), {0.5f, 0.5f}, {1.0f, 1.0f}, {1.0f, 0.0f}, Material::Metal);
        AddTriangle(mesh, vehicle, point(halfWidth, 0.0f), point(halfWidth, a0),
                    point(halfWidth, a1), {0.5f, 0.5f}, {1.0f, 0.0f}, {1.0f, 1.0f}, Material::Metal);
    }
}

}  // namespace

VehicleSystem::VehicleSystem() { Reset(); }

void VehicleSystem::Reset() {
    vehicles_[0] = {VehicleKind::Car, {23.5f, 0.0f, 52.0f}, 0.0f, 0.0f, 0.0f, 0.0f,
                    1.95f, 4.2f, 17.0f, 6.5f, 1.55f};
    vehicles_[1] = {VehicleKind::Motorcycle, {12.5f, 0.0f, 52.0f}, 0.0f, 0.0f, 0.0f, 0.0f,
                    1.25f, 3.1f, 21.0f, 8.5f, 2.15f};
    activeIndex_ = -1;
    RebuildMeshes();
}

size_t VehicleSystem::GeometryStorageBytes() const {
    size_t bytes = 0;
    for (const Mesh& mesh : meshes_) bytes += mesh.triangles.capacity() * sizeof(Triangle);
    return bytes;
}

const char* VehicleSystem::VehicleName(size_t index) const {
    return vehicles_[index].kind == VehicleKind::Car ? "CAR" : "MOTORCYCLE";
}

int VehicleSystem::NearbyVehicle(Vec3 position) const {
    if (activeIndex_ >= 0) return -1;
    int closest = -1;
    float bestDistance = 1000000.0f;
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        const Vehicle& vehicle = vehicles_[i];
        const float distance = DistanceSquared(position, vehicle.position);
        if (distance <= vehicle.interactionRadius * vehicle.interactionRadius && distance < bestDistance) {
            closest = static_cast<int>(i);
            bestDistance = distance;
        }
    }
    return closest;
}

bool VehicleSystem::TryEnterNearest(Player& player, const CityWorld& world) {
    if (activeIndex_ >= 0 || world.IsInside()) return false;
    const int nearest = NearbyVehicle(player.position);
    if (nearest < 0) return false;
    activeIndex_ = nearest;
    Vehicle& vehicle = vehicles_[static_cast<size_t>(activeIndex_)];
    vehicle.speed = 0.0f;
    vehicle.steering = 0.0f;
    player.position = vehicle.position;
    player.speed = 0.0f;
    return true;
}

bool VehicleSystem::TryExit(Player& player, const CityWorld& world) {
    if (activeIndex_ < 0) return false;
    Vehicle& vehicle = vehicles_[static_cast<size_t>(activeIndex_)];
    const Vec3 right = RightFromYaw(vehicle.yaw);
    const float exitDistance = vehicle.collisionRadius + 0.72f;
    for (float side : {-1.0f, 1.0f}) {
        const Vec3 candidate = vehicle.position + right * (side * exitDistance);
        if (!world.VehiclePositionClear(candidate, 0.35f)) continue;
        bool clearOfOtherVehicles = true;
        for (size_t i = 0; i < vehicles_.size(); ++i) {
            if (static_cast<int>(i) == activeIndex_) continue;
            const float minDistance = vehicles_[i].collisionRadius + 0.45f;
            if (DistanceSquared(candidate, vehicles_[i].position) < minDistance * minDistance) {
                clearOfOtherVehicles = false;
                break;
            }
        }
        if (!clearOfOtherVehicles) continue;
        player.position = candidate;
        player.yaw = vehicle.yaw;
        player.speed = 0.0f;
        vehicle.speed = 0.0f;
        activeIndex_ = -1;
        return true;
    }
    return false;
}

void VehicleSystem::Update(const CityWorld& world, Player& player, float throttle,
                           float steering, bool brake, float deltaSeconds) {
    if (activeIndex_ < 0) return;
    Vehicle& vehicle = vehicles_[static_cast<size_t>(activeIndex_)];
    const float dt = Clamp(deltaSeconds, 0.0f, 0.08f);
    vehicle.steering = Clamp(steering, -1.0f, 1.0f);
    throttle = Clamp(throttle, -1.0f, 1.0f);
    const float reverseSpeed = vehicle.kind == VehicleKind::Car ? 4.0f : 5.0f;
    if (brake) {
        const float brakeStep = 18.0f * dt;
        if (vehicle.speed > brakeStep) vehicle.speed -= brakeStep;
        else if (vehicle.speed < -brakeStep) vehicle.speed += brakeStep;
        else vehicle.speed = 0.0f;
    } else if (throttle > 0.04f) {
        vehicle.speed = std::min(vehicle.maximumSpeed, vehicle.speed + throttle * vehicle.acceleration * dt);
    } else if (throttle < -0.04f) {
        if (vehicle.speed > 0.0f)
            vehicle.speed = std::max(0.0f, vehicle.speed + throttle * 15.0f * dt);
        else
            vehicle.speed = std::max(-reverseSpeed, vehicle.speed + throttle * vehicle.acceleration * dt);
    } else {
        const float friction = 1.35f * dt;
        if (vehicle.speed > friction) vehicle.speed -= friction;
        else if (vehicle.speed < -friction) vehicle.speed += friction;
        else vehicle.speed = 0.0f;
    }

    const float speedFraction = std::min(1.0f, fabsf(vehicle.speed) / vehicle.maximumSpeed);
    const float steeringStrength = speedFraction;
    vehicle.yaw += vehicle.steering * vehicle.turnRate * steeringStrength *
                   (vehicle.speed < -0.05f ? -1.0f : 1.0f) * dt;
    const Vec3 start = vehicle.position;
    world.MoveVehicle(vehicle.position, HeadingFromYaw(vehicle.yaw) * (vehicle.speed * dt),
                      vehicle.collisionRadius);
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        if (static_cast<int>(i) == activeIndex_) continue;
        const float minimumDistance = vehicle.collisionRadius + vehicles_[i].collisionRadius;
        if (DistanceSquared(vehicle.position, vehicles_[i].position) < minimumDistance * minimumDistance) {
            vehicle.position = start;
            vehicle.speed = 0.0f;
            break;
        }
    }
    if (DistanceSquared(start, vehicle.position) < 0.000001f && fabsf(vehicle.speed) > 0.15f)
        vehicle.speed = 0.0f;
    vehicle.wheelRotation += vehicle.speed * dt / (vehicle.kind == VehicleKind::Car ? 0.37f : 0.30f);
    player.position = vehicle.position;
    player.yaw = vehicle.yaw;
    player.speed = fabsf(vehicle.speed);
    RebuildMeshes();
}

void VehicleSystem::BuildMesh(const Vehicle& vehicle, Mesh& mesh) const {
    mesh.triangles.clear();
    mesh.twoSided = false;
    mesh.center = vehicle.position + Vec3{0.0f, 0.7f, 0.0f};
    mesh.radius = vehicle.kind == VehicleKind::Car ? 3.6f : 2.1f;
    if (vehicle.kind == VehicleKind::Car) {
        // Low-poly sedan: body, hood, cabin, glazed windows, bumpers and animated wheels.
        Box(mesh, vehicle, {-0.82f, 0.26f, -1.78f}, {0.82f, 0.78f, 1.78f}, Material::Metal);
        Box(mesh, vehicle, {-0.78f, 0.69f, -1.62f}, {0.78f, 0.96f, -0.48f}, Material::Metal);
        // Open the cabin side/rear window apertures instead of hiding the driver
        // behind a solid box; window panes are composited after opaque geometry.
        Box(mesh, vehicle, {-0.68f, 0.78f, -0.55f}, {0.68f, 1.00f, 0.92f}, Material::Metal);
        Box(mesh, vehicle, {-0.59f, 1.46f, -0.40f}, {0.59f, 1.57f, 0.78f}, Material::Metal);
        for (float side : {-1.0f, 1.0f}) {
            const float outerX = side < 0.0f ? -0.68f : 0.60f;
            const float innerX = side < 0.0f ? -0.60f : 0.68f;
            Box(mesh, vehicle, {outerX, 0.94f, -0.57f}, {innerX, 1.50f, -0.42f}, Material::Metal);
            Box(mesh, vehicle, {outerX, 0.94f, 0.18f}, {innerX, 1.50f, 0.30f}, Material::Metal);
            Box(mesh, vehicle, {outerX, 0.94f, 0.75f}, {innerX, 1.50f, 0.91f}, Material::Metal);
        }
        Box(mesh, vehicle, {-0.77f, 0.24f, -1.91f}, {0.77f, 0.40f, -1.73f}, Material::Limestone);
        Box(mesh, vehicle, {-0.77f, 0.24f, 1.73f}, {0.77f, 0.40f, 1.91f}, Material::Limestone);
        Quad(mesh, vehicle, {-0.58f, 0.92f, -0.61f}, {-0.52f, 1.42f, -0.42f},
             {0.52f, 1.42f, -0.42f}, {0.58f, 0.92f, -0.61f}, Material::Glass);
        Quad(mesh, vehicle, {0.58f, 0.91f, 0.88f}, {0.50f, 1.40f, 0.76f},
             {-0.50f, 1.40f, 0.76f}, {-0.58f, 0.91f, 0.88f}, Material::Glass);
        for (float side : {-1.0f, 1.0f}) {
            const float x = side * 0.692f;
            Quad(mesh, vehicle, {x, 0.95f, -0.32f}, {x * 0.89f, 1.37f, -0.22f},
                 {x * 0.89f, 1.37f, 0.24f}, {x, 0.95f, 0.29f}, Material::Glass);
            Quad(mesh, vehicle, {x, 0.95f, 0.39f}, {x * 0.89f, 1.37f, 0.35f},
                 {x * 0.89f, 1.37f, 0.70f}, {x, 0.95f, 0.78f}, Material::Glass);
            const float mirrorX = side * 0.83f;
            Box(mesh, vehicle, {mirrorX - 0.04f, 0.30f, -0.16f},
                 {mirrorX + 0.04f, 0.38f, 0.10f}, Material::Limestone);
            for (float z : {-1.15f, 1.15f})
                Wheel(mesh, vehicle, {side * 0.82f, 0.36f, z}, 0.36f, 0.24f,
                      vehicle.wheelRotation, z < 0.0f ? vehicle.steering * 0.20f : 0.0f);
        }
        Box(mesh, vehicle, {-0.60f, 0.54f, -1.94f}, {-0.29f, 0.72f, -1.91f}, Material::Sign);
        Box(mesh, vehicle, {0.29f, 0.54f, -1.94f}, {0.60f, 0.72f, -1.91f}, Material::Sign);
        Box(mesh, vehicle, {-0.57f, 0.52f, 1.90f}, {-0.30f, 0.70f, 1.94f}, Material::RoadPaint);
        Box(mesh, vehicle, {0.30f, 0.52f, 1.90f}, {0.57f, 0.70f, 1.94f}, Material::RoadPaint);
    } else {
        // Motorcycle: two thin rotating wheels, frame, engine, fuel tank, seat and handlebar.
        Wheel(mesh, vehicle, {0.0f, 0.31f, -0.91f}, 0.30f, 0.15f, vehicle.wheelRotation,
              vehicle.steering * 0.30f);
        Wheel(mesh, vehicle, {0.0f, 0.31f, 0.82f}, 0.30f, 0.15f, vehicle.wheelRotation);
        Box(mesh, vehicle, {-0.12f, 0.48f, -0.60f}, {0.12f, 0.60f, 0.42f}, Material::Metal);
        Box(mesh, vehicle, {-0.29f, 0.53f, -0.29f}, {0.29f, 0.92f, 0.20f}, Material::Metal);
        Box(mesh, vehicle, {-0.25f, 0.86f, -0.35f}, {0.25f, 1.05f, 0.10f}, Material::Metal);
        Box(mesh, vehicle, {-0.25f, 0.91f, 0.10f}, {0.25f, 1.02f, 0.62f}, Material::Shoes);
        Box(mesh, vehicle, {-0.06f, 0.54f, -0.84f}, {0.06f, 1.02f, -0.35f}, Material::Limestone);
        Box(mesh, vehicle, {-0.48f, 0.98f, -0.89f}, {0.48f, 1.06f, -0.79f}, Material::Metal);
        Box(mesh, vehicle, {-0.24f, 0.90f, -0.91f}, {0.24f, 1.04f, -0.85f}, Material::Sign);
        Box(mesh, vehicle, {-0.34f, 0.38f, -0.24f}, {0.34f, 0.56f, 0.25f}, Material::Metal);
        Box(mesh, vehicle, {-0.39f, 0.55f, -0.02f}, {-0.21f, 0.62f, 0.18f}, Material::Limestone);
        Box(mesh, vehicle, {0.21f, 0.55f, -0.02f}, {0.39f, 0.62f, 0.18f}, Material::Limestone);
    }
}

void VehicleSystem::RebuildMeshes() {
    for (size_t i = 0; i < vehicles_.size(); ++i) BuildMesh(vehicles_[i], meshes_[i]);
}

}  // namespace afterlife
