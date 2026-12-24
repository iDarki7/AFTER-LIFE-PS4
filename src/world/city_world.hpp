#pragma once

#include "../engine/software_renderer.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace afterlife {

struct Collider {
    float minX, maxX, minZ, maxZ;
};

enum class InteractionKind { EnterInterior, ExitInterior, Inspect };

struct Interactable {
    Vec3 position;
    float radius = 2.0f;
    std::string label;
    InteractionKind kind = InteractionKind::Inspect;
};

struct Player {
    Vec3 position{18.0f, 0.0f, 52.0f};
    float yaw = 0.0f;
    float gait = 0.0f;
    float speed = 0.0f;
};

enum class PlayerPose { Standing, CarDriver, MotorcycleRider };

class CityWorld {
public:
    CityWorld();
    void Build();

    std::vector<const Mesh*> VisibleMeshes(Vec3 cameraPosition, Vec3 forward) const;
    const std::vector<const Mesh*>& StaticMeshes() const { return staticMeshes_; }
    Mesh BuildPlayerMesh(const Player& player) const;
    void BuildPlayerMesh(const Player& player, Mesh& reusableMesh,
                         PlayerPose pose = PlayerPose::Standing) const;
    bool MovePlayer(Player& player, Vec3 displacement) const;
    bool MoveVehicle(Vec3& position, Vec3 displacement, float radius) const;
    bool VehiclePositionClear(Vec3 position, float radius) const;
    size_t StaticTriangleCount() const;
    size_t GeometryStorageBytes() const;
    const Interactable* NearestInteractable(Vec3 position) const;
    bool Activate(const Interactable* interactable, Player& player);
    bool IsInside() const { return inside_; }
    const std::string& SceneName() const { return inside_ ? interiorName_ : districtName_; }

private:
    struct Chunk {
        Mesh mesh;
        Vec3 center;
        float radius;
    };
    std::vector<Chunk> chunks_;
    std::vector<const Mesh*> staticMeshes_;
    std::vector<Collider> colliders_;
    std::vector<Collider> interiorColliders_;
    std::vector<Interactable> interactables_;
    Mesh interior_;
    bool inside_ = false;
    Vec3 doorPosition_{7.5f, 0.0f, 7.5f};
    std::string districtName_ = "Basra Riverside District";
    std::string interiorName_ = "Apartment 01 - Test Interior";
};

Camera FollowCamera(const Player& player, float yaw, float pitch, float smoothX, float smoothZ);

}  // namespace afterlife
