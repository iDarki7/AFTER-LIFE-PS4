#include "engine/input_state.hpp"
#include "engine/software_renderer.hpp"
#include "world/city_world.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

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
