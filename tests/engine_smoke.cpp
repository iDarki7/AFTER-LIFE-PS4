#include "engine/input_state.hpp"
#include "engine/software_renderer.hpp"
#include "world/city_world.hpp"
#include "world/vehicle_system.hpp"

#include <cassert>
#include <cstdint>
#include <math.h>
#include <vector>

namespace {

bool NearlyEqual(float a, float b, float epsilon = 0.0001f) {
    return fabsf(a - b) <= epsilon;
}

}  // namespace

int main() {
    using namespace afterlife;

    KeyboardState keyboard;
    keyboard.up = keyboard.down = keyboard.left = keyboard.right = true;
    keyboard.run = keyboard.brake = keyboard.interact = keyboard.pause = true;
    keyboard.confirm = keyboard.cancel = true;
    keyboard.Clear();
    assert(!keyboard.up && !keyboard.down && !keyboard.left && !keyboard.right);
    assert(!keyboard.run && !keyboard.brake && !keyboard.interact && !keyboard.pause);
    assert(!keyboard.confirm && !keyboard.cancel);

    ButtonEdge menuAction;
    assert(!menuAction.Pressed(false));
    assert(menuAction.Pressed(true));
    assert(!menuAction.Pressed(true));
    assert(!menuAction.Pressed(false));
    assert(menuAction.Pressed(true));

    const float diagonal = 0.70710678118f;
    const float directions[8][2] = {
        {0.0f, 1.0f}, {diagonal, diagonal}, {1.0f, 0.0f},
        {diagonal, -diagonal}, {0.0f, -1.0f}, {-diagonal, -diagonal},
        {-1.0f, 0.0f}, {-diagonal, diagonal}
    };
    const float cameraAngles[] = {0.0f, kPi * 0.5f, kPi, kPi * 1.5f, 0.37f};
    for (float yaw : cameraAngles) {
        const Vec3 heading = HeadingFromYaw(yaw);
        const Vec3 right = RightFromYaw(yaw);
        const Vec3 cameraOffset = FollowCameraOffset(yaw, 5.4f, 3.0f);
        assert(NearlyEqual(Length(heading), 1.0f));
        assert(NearlyEqual(Length(right), 1.0f));
        assert(NearlyEqual(Dot(heading, right), 0.0f));
        assert(NearlyEqual(cameraOffset.x * heading.x + cameraOffset.z * heading.z,
                           -5.4f));
        const Vec3 modelForward = RotateByGameYaw({0.0f, 0.0f, -1.0f}, yaw);
        assert(NearlyEqual(modelForward.x, heading.x));
        assert(NearlyEqual(modelForward.z, heading.z));

        for (const auto& direction : directions) {
            const Vec3 move = CameraRelativeMove(yaw, direction[0], direction[1]);
            assert(NearlyEqual(Length(move), 1.0f));
            assert(NearlyEqual(Dot(move, right), direction[0]));
            assert(NearlyEqual(Dot(move, heading), direction[1]));
            const float facingYaw = YawFromDirection(move.x, move.z);
            const Vec3 facing = RotateByGameYaw({0.0f, 0.0f, -1.0f}, facingYaw);
            assert(NearlyEqual(facing.x, move.x));
            assert(NearlyEqual(facing.z, move.z));
        }
    }

    Camera cullingCamera;
    cullingCamera.position = {0.0f, 0.0f, 0.0f};
    cullingCamera.forward = {0.0f, 0.0f, -1.0f};
    Mesh visibleSphere;
    visibleSphere.center = {0.0f, 0.0f, -5.0f};
    visibleSphere.radius = 1.0f;
    assert(MeshInCameraFrustum(visibleSphere, cullingCamera, 640, 360));
    visibleSphere.center = {0.0f, 0.0f, 5.0f};
    assert(!MeshInCameraFrustum(visibleSphere, cullingCamera, 640, 360));
    visibleSphere.center = {1000.0f, 0.0f, -5.0f};
    assert(!MeshInCameraFrustum(visibleSphere, cullingCamera, 640, 360));

    CityWorld world;
    Player player;
    assert(world.StaticMeshes().size() >= 20);
    for (const Mesh* staticMesh : world.StaticMeshes())
        assert(staticMesh && staticMesh->staticGeometry);
    const Vec3 original = player.position;
    world.MovePlayer(player, {0.0f, 0.0f, -0.5f});
    assert(DistanceSquared(original, player.position) > 0.01f);

    // The main avenue is walkable; the adjacent block footprint should stop the capsule.
    player.position = {18.0f, 0.0f, 36.0f};
    for (int step = 0; step < 100; ++step) world.MovePlayer(player, {-0.25f, 0.0f, 0.0f});
    assert(player.position.x > 7.0f && player.position.x < 11.0f);

    player.position = {0.0f, 0.0f, 9.55f};
    const Interactable* door = world.NearestInteractable(player.position);
    assert(door && door->kind == InteractionKind::EnterInterior);
    assert(world.Activate(door, player));
    assert(world.IsInside());
    const Interactable* exit = world.NearestInteractable(player.position);
    assert(exit && exit->kind == InteractionKind::ExitInterior);
    assert(world.Activate(exit, player));
    assert(!world.IsInside());

    VehicleSystem vehicles;
    assert(world.VehiclePositionClear(vehicles.GetVehicle(0).position,
                                     vehicles.GetVehicle(0).collisionRadius));
    assert(world.VehiclePositionClear(vehicles.GetVehicle(1).position,
                                     vehicles.GetVehicle(1).collisionRadius));
    assert(vehicles.GetMesh(0).triangles.size() > 150);
    assert(vehicles.GetMesh(1).triangles.size() > 80);

    player.position = {19.5f, 0.0f, 52.0f};
    assert(vehicles.NearbyVehicle(player.position) == 0);
    assert(vehicles.TryEnterNearest(player, world));
    assert(vehicles.ActiveVehicleIndex() == 0);
    const Vec3 carStart = player.position;
    for (int frame = 0; frame < 45; ++frame)
        vehicles.Update(world, player, 1.0f, 0.35f, false, 1.0f / 30.0f);
    assert(DistanceSquared(carStart, player.position) > 1.0f);
    assert(fabsf(vehicles.GetVehicle(0).wheelRotation) > 1.0f);
    assert(fabsf(vehicles.GetVehicle(0).yaw) > 0.05f);
    const float carSpeed = vehicles.GetVehicle(0).speed;
    vehicles.Update(world, player, 0.0f, 0.0f, true, 1.0f / 30.0f);
    assert(vehicles.GetVehicle(0).speed < carSpeed);
    assert(vehicles.TryExit(player, world));
    assert(vehicles.ActiveVehicleIndex() == -1);

    player.position = {12.5f, 0.0f, 55.0f};
    assert(vehicles.NearbyVehicle(player.position) == 1);
    assert(vehicles.TryEnterNearest(player, world));
    assert(vehicles.ActiveVehicleIndex() == 1);
    const Vec3 bikeStart = player.position;
    for (int frame = 0; frame < 45; ++frame)
        vehicles.Update(world, player, 1.0f, -0.25f, false, 1.0f / 30.0f);
    assert(DistanceSquared(bikeStart, player.position) > 1.0f);
    assert(fabsf(vehicles.GetVehicle(1).wheelRotation) > 1.0f);
    assert(vehicles.TryExit(player, world));
    assert(vehicles.ActiveVehicleIndex() == -1);

    Vec3 approachingWall{23.0f, 0.0f, 36.0f};
    assert(world.VehiclePositionClear(approachingWall, 1.65f));
    world.MoveVehicle(approachingWall, {8.0f, 0.0f, 0.0f}, 1.65f);
    assert(approachingWall.x > 24.3f && approachingWall.x < 24.6f);
    assert(!world.VehiclePositionClear({27.0f, 0.0f, 36.0f}, 1.65f));

    SoftwareRenderer renderer(320, 180);
    assert(renderer.LoadTextures("assets/textures"));
    player.position = {18.0f, 0.0f, 52.0f};
    Camera camera = FollowCamera(player, 0.0f, 0.12f, player.position.x, player.position.z);
    std::vector<const Mesh*> meshes = world.VisibleMeshes(camera.position, camera.forward);
    Mesh playerMesh = world.BuildPlayerMesh(player);
    assert(playerMesh.triangles.size() > 100);
    meshes.push_back(&playerMesh);
    renderer.Render(meshes, camera);
    assert(renderer.TrianglesSubmitted() > 1000);
    assert(renderer.TrianglesRasterized() > 500);
    unsigned distinct = 0;
    const uint32_t first = renderer.Pixels().front();
    for (uint32_t pixel : renderer.Pixels()) distinct += pixel != first;
    assert(distinct > 1000);

    // Verify the complete avatar contributes visible pixels across camera rotations
    // and gait poses, and that its mesh storage can be reused safely frame-to-frame.
    Mesh reusablePlayerMesh;
    const float viewAngles[] = {0.0f, kPi * 0.5f, kPi, kPi * 1.5f};
    for (size_t view = 0; view < 4; ++view) {
        player.yaw = viewAngles[view];
        player.gait = view < 2 ? 1.1f : 10.7f;
        camera = FollowCamera(player, viewAngles[view], 0.12f, player.position.x, player.position.z);
        meshes = world.VisibleMeshes(camera.position, camera.forward);
        renderer.Render(meshes, camera);
        const std::vector<uint32_t> withoutPlayer = renderer.Pixels();
        world.BuildPlayerMesh(player, reusablePlayerMesh);
        assert(reusablePlayerMesh.triangles.size() > 100);
        assert(MeshInCameraFrustum(reusablePlayerMesh, camera, renderer.Width(), renderer.Height()));
        meshes.push_back(&reusablePlayerMesh);
        renderer.Render(meshes, camera);
        size_t playerPixelChanges = 0;
        for (size_t pixel = 0; pixel < withoutPlayer.size(); ++pixel)
            playerPixelChanges += withoutPlayer[pixel] != renderer.Pixels()[pixel];
        assert(playerPixelChanges > 20);
        meshes.pop_back();
        const size_t allocatedCapacity = reusablePlayerMesh.triangles.capacity();
        world.BuildPlayerMesh(player, reusablePlayerMesh);
        assert(reusablePlayerMesh.triangles.capacity() == allocatedCapacity);
    }

    // A driver/rider is part of the rendered scene while a vehicle is active.
    for (size_t vehicleIndex = 0; vehicleIndex < 2; ++vehicleIndex) {
        VehicleSystem visibilityVehicles;
        Player vehiclePlayer;
        vehiclePlayer.position = visibilityVehicles.GetVehicle(vehicleIndex).position;
        assert(visibilityVehicles.TryEnterNearest(vehiclePlayer, world));
        const Vehicle& vehicle = visibilityVehicles.GetVehicle(vehicleIndex);
        vehiclePlayer.yaw = vehicle.yaw;
        camera = FollowCamera(vehiclePlayer, vehicle.yaw, 0.12f,
                              vehicle.position.x, vehicle.position.z);
        meshes = world.VisibleMeshes(camera.position, camera.forward);
        meshes.push_back(&visibilityVehicles.GetMesh(vehicleIndex));
        renderer.Render(meshes, camera);
        const std::vector<uint32_t> withoutAvatar = renderer.Pixels();
        Player renderedVehiclePlayer = vehiclePlayer;
        const PlayerPose pose = vehicle.kind == VehicleKind::Car
            ? PlayerPose::CarDriver : PlayerPose::MotorcycleRider;
        if (pose == PlayerPose::CarDriver) {
            renderedVehiclePlayer.position = vehicle.position + RotateByGameYaw({-0.30f, 0.0f, -0.02f}, vehicle.yaw);
        } else {
            renderedVehiclePlayer.position = vehicle.position + RotateByGameYaw({0.0f, 0.12f, 0.04f}, vehicle.yaw);
        }
        world.BuildPlayerMesh(renderedVehiclePlayer, reusablePlayerMesh, pose);
        meshes.push_back(&reusablePlayerMesh);
        renderer.Render(meshes, camera);
        size_t avatarPixelChanges = 0;
        for (size_t pixel = 0; pixel < withoutAvatar.size(); ++pixel)
            avatarPixelChanges += withoutAvatar[pixel] != renderer.Pixels()[pixel];
        assert(avatarPixelChanges > 20);
    }
    return 0;
}
