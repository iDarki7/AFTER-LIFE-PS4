#include "engine/input_state.hpp"
#include "engine/software_renderer.hpp"
#include "world/city_world.hpp"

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
    keyboard.run = keyboard.interact = keyboard.pause = true;
    keyboard.confirm = keyboard.cancel = true;
    keyboard.Clear();
    assert(!keyboard.up && !keyboard.down && !keyboard.left && !keyboard.right);
    assert(!keyboard.run && !keyboard.interact && !keyboard.pause);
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

    CityWorld world;
    Player player;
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
    return 0;
}
