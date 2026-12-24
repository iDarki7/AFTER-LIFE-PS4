#pragma once

#include "city_world.hpp"

#include <array>
#include <cstddef>

namespace afterlife {

enum class VehicleKind { Car, Motorcycle };

struct Vehicle {
    VehicleKind kind = VehicleKind::Car;
    Vec3 position;
    float yaw = 0.0f;
    float speed = 0.0f;
    float wheelRotation = 0.0f;
    float steering = 0.0f;
    float collisionRadius = 1.0f;
    float interactionRadius = 3.0f;
    float maximumSpeed = 0.0f;
    float acceleration = 0.0f;
    float turnRate = 0.0f;
};

class VehicleSystem {
public:
    VehicleSystem();
    void Reset();

    int ActiveVehicleIndex() const { return activeIndex_; }
    const Vehicle& GetVehicle(size_t index) const { return vehicles_[index]; }
    const Mesh& GetMesh(size_t index) const { return meshes_[index]; }
    size_t GeometryStorageBytes() const;
    const char* VehicleName(size_t index) const;
    int NearbyVehicle(Vec3 position) const;
    bool TryEnterNearest(Player& player, const CityWorld& world);
    bool TryExit(Player& player, const CityWorld& world);
    void Update(const CityWorld& world, Player& player, float throttle,
                float steering, bool brake, float deltaSeconds);
    void RebuildMeshes();

private:
    std::array<Vehicle, 2> vehicles_{};
    std::array<Mesh, 2> meshes_{};
    int activeIndex_ = -1;

    void BuildMesh(const Vehicle& vehicle, Mesh& mesh) const;
};

}  // namespace afterlife
