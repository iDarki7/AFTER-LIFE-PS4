#include "city_world.hpp"

#include <algorithm>
#include <math.h>
#include <cstdint>
#include <utility>

namespace afterlife {
namespace {

float Hash01(int a, int b, int c) {
    uint32_t n = static_cast<uint32_t>(a) * 0x8da6b343u ^
                 static_cast<uint32_t>(b) * 0xd8163841u ^
                 static_cast<uint32_t>(c) * 0xcb1ab31fu;
    n ^= n >> 13;
    n *= 0x85ebca6bu;
    n ^= n >> 16;
    return static_cast<float>(n & 0xffffu) / 65535.0f;
}

float FaceLight(Vec3 normal) {
    normal = Normalize(normal);
    const Vec3 sun = Normalize({-0.42f, 0.88f, 0.26f});
    return Clamp(0.56f + std::max(0.0f, Dot(normal, sun)) * 0.54f, 0.48f, 1.12f);
}

void AddTriangle(Mesh& mesh, Vertex a, Vertex b, Vertex c, Material material) {
    const Vec3 normal = Cross(b.position - a.position, c.position - a.position);
    const float light = FaceLight(normal);
    a.light *= light;
    b.light *= light;
    c.light *= light;
    Triangle triangle;
    triangle.v[0] = a;
    triangle.v[1] = b;
    triangle.v[2] = c;
    triangle.center = (a.position + b.position + c.position) / 3.0f;
    triangle.normal = normal;
    triangle.material = material;
    mesh.triangles.push_back(triangle);
}

void Quad(Mesh& mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Material material,
          float uRepeat = 1.0f, float vRepeat = 1.0f) {
    const Vertex va{a, {0.0f, 0.0f}, 1.0f};
    const Vertex vb{b, {0.0f, vRepeat}, 1.0f};
    const Vertex vc{c, {uRepeat, vRepeat}, 1.0f};
    const Vertex vd{d, {uRepeat, 0.0f}, 1.0f};
    AddTriangle(mesh, va, vb, vc, material);
    AddTriangle(mesh, va, vc, vd, material);
}

void Box(Mesh& mesh, Vec3 lo, Vec3 hi, Material material, float repeat = 1.0f) {
    const Vec3 p000{lo.x, lo.y, lo.z}, p001{lo.x, lo.y, hi.z};
    const Vec3 p010{lo.x, hi.y, lo.z}, p011{lo.x, hi.y, hi.z};
    const Vec3 p100{hi.x, lo.y, lo.z}, p101{hi.x, lo.y, hi.z};
    const Vec3 p110{hi.x, hi.y, lo.z}, p111{hi.x, hi.y, hi.z};
    Quad(mesh, p000, p010, p110, p100, material, repeat, repeat);
    Quad(mesh, p101, p111, p011, p001, material, repeat, repeat);
    Quad(mesh, p001, p011, p010, p000, material, repeat, repeat);
    Quad(mesh, p100, p110, p111, p101, material, repeat, repeat);
    Quad(mesh, p010, p011, p111, p110, material, repeat, repeat);
    Quad(mesh, p001, p000, p100, p101, material, repeat, repeat);
}

void Cylinder(Mesh& mesh, Vec3 bottom, Vec3 top, float radiusBottom, float radiusTop,
              Material material, int sides = 9) {
    const Vec3 axis = Normalize(top - bottom);
    Vec3 tangent = Normalize(Cross(axis, {0.0f, 0.0f, 1.0f}));
    if (Length(tangent) < 0.1f) tangent = Normalize(Cross(axis, {1.0f, 0.0f, 0.0f}));
    const Vec3 bitangent = Normalize(Cross(axis, tangent));
    for (int i = 0; i < sides; ++i) {
        const float a0 = (2.0f * kPi * i) / sides;
        const float a1 = (2.0f * kPi * (i + 1)) / sides;
        const Vec3 radial0 = tangent * cosf(a0) + bitangent * sinf(a0);
        const Vec3 radial1 = tangent * cosf(a1) + bitangent * sinf(a1);
        const Vec3 b0 = bottom + radial0 * radiusBottom;
        const Vec3 b1 = bottom + radial1 * radiusBottom;
        const Vec3 t0 = top + radial0 * radiusTop;
        const Vec3 t1 = top + radial1 * radiusTop;
        Quad(mesh, b0, t0, t1, b1, material, 1.0f / sides, 1.0f);
    }
}

void Ellipsoid(Mesh& mesh, Vec3 center, Vec3 radius, Material material, int rings = 7, int sides = 10) {
    for (int r = 0; r < rings; ++r) {
        const float p0 = -0.5f * kPi + kPi * static_cast<float>(r) / rings;
        const float p1 = -0.5f * kPi + kPi * static_cast<float>(r + 1) / rings;
        for (int s = 0; s < sides; ++s) {
            const float t0 = 2.0f * kPi * static_cast<float>(s) / sides;
            const float t1 = 2.0f * kPi * static_cast<float>(s + 1) / sides;
            auto point = [&](float p, float t) {
                return Vec3{center.x + radius.x * cosf(p) * cosf(t),
                            center.y + radius.y * sinf(p),
                            center.z + radius.z * cosf(p) * sinf(t)};
            };
            Quad(mesh, point(p0, t0), point(p1, t0), point(p1, t1), point(p0, t1), material,
                 1.0f / sides, 1.0f / rings);
        }
    }
}

void AddWindow(Mesh& mesh, float x, float y, float z, float width, float height, bool balcony) {
    const float paneZ = z + 0.06f;
    const float frame = 0.075f;
    Box(mesh, {x - frame, y - frame, paneZ}, {x + width + frame, y + height + frame, paneZ + 0.04f}, Material::Metal, 0.15f);
    Quad(mesh, {x, y, paneZ + 0.05f}, {x, y + height, paneZ + 0.05f},
         {x + width, y + height, paneZ + 0.05f}, {x + width, y, paneZ + 0.05f}, Material::Glass, 1.0f, 1.0f);
    Box(mesh, {x + width * 0.48f, y, paneZ + 0.055f},
        {x + width * 0.52f, y + height, paneZ + 0.09f}, Material::Metal, 0.1f);
    Box(mesh, {x, y + height * 0.47f, paneZ + 0.06f},
        {x + width, y + height * 0.51f, paneZ + 0.10f}, Material::Metal, 0.1f);
    Box(mesh, {x - 0.16f, y - 0.16f, paneZ + 0.08f},
        {x + width + 0.16f, y - 0.04f, paneZ + 0.22f}, Material::Limestone, 0.2f);
    if (balcony) {
        const float balconyZ = paneZ + 0.70f;
        Box(mesh, {x - 0.38f, y - 0.22f, balconyZ - 0.65f},
            {x + width + 0.38f, y - 0.08f, balconyZ + 0.05f}, Material::Limestone, 0.3f);
        Box(mesh, {x - 0.34f, y + 0.62f, balconyZ - 0.58f},
            {x + width + 0.34f, y + 0.73f, balconyZ - 0.49f}, Material::Metal, 0.2f);
        for (int rail = 0; rail < 5; ++rail) {
            const float rx = x - 0.3f + (width + 0.6f) * rail / 4.0f;
            Box(mesh, {rx - 0.035f, y - 0.08f, balconyZ - 0.58f},
                {rx + 0.035f, y + 0.64f, balconyZ - 0.49f}, Material::Metal, 0.08f);
        }
    }
}

void AddStorefrontAwning(Mesh& mesh, float x0, float x1, float wallZ, int style) {
    const float span = x1 - x0;
    if (span < 0.55f) return;
    const int panels = std::max(1, static_cast<int>(span / 1.05f));
    const float panelWidth = span / panels;
    for (int panel = 0; panel < panels; ++panel) {
        const float left = x0 + panel * panelWidth + 0.025f;
        const float right = x0 + (panel + 1) * panelWidth - 0.025f;
        if (right <= left) continue;
        const Material fabric = ((panel + style) & 1) ? Material::RoadPaint : Material::Sign;
        const float backZ = wallZ + 0.20f;
        const float frontZ = wallZ + 0.88f;
        const float backY = 2.46f;
        const float frontY = 2.21f;
        // Sloped fabric canopy and hanging valance: simple static geometry, no new draw calls.
        Quad(mesh, {left, backY, backZ}, {left, frontY, frontZ},
             {right, frontY, frontZ}, {right, backY, backZ}, fabric, 0.65f, 0.9f);
        Quad(mesh, {right, 1.99f, frontZ}, {right, frontY, frontZ},
             {left, frontY, frontZ}, {left, 1.99f, frontZ}, fabric, 0.65f, 0.28f);
    }
}

void AddSideWindow(Mesh& mesh, float wallX, float y, float z, float width, float height, bool facesPositiveX) {
    const float x = wallX + (facesPositiveX ? 0.06f : -0.06f);
    const float direction = facesPositiveX ? 1.0f : -1.0f;
    Box(mesh, {std::min(x, x + direction * 0.04f), y - 0.07f, z - 0.07f},
        {std::max(x, x + direction * 0.04f), y + height + 0.07f, z + width + 0.07f}, Material::Metal, 0.15f);
    if (facesPositiveX) {
        Quad(mesh, {x + 0.05f, y, z}, {x + 0.05f, y + height, z},
             {x + 0.05f, y + height, z + width}, {x + 0.05f, y, z + width}, Material::Glass, 1.0f, 1.0f);
    } else {
        Quad(mesh, {x - 0.05f, y, z + width}, {x - 0.05f, y + height, z + width},
             {x - 0.05f, y + height, z}, {x - 0.05f, y, z}, Material::Glass, 1.0f, 1.0f);
    }
    const float mullionX0 = std::min(x + direction * 0.055f, x + direction * 0.095f);
    const float mullionX1 = std::max(x + direction * 0.055f, x + direction * 0.095f);
    Box(mesh, {mullionX0, y, z + width * 0.48f}, {mullionX1, y + height, z + width * 0.52f}, Material::Metal, 0.1f);
    Box(mesh, {mullionX0, y + height * 0.47f, z}, {mullionX1, y + height * 0.51f, z + width}, Material::Metal, 0.1f);
    Box(mesh, {std::min(wallX, x + direction * 0.19f), y - 0.15f, z - 0.15f},
        {std::max(wallX, x + direction * 0.19f), y - 0.04f, z + width + 0.15f}, Material::Limestone, 0.2f);
}

void AddBuilding(Mesh& mesh, std::vector<Collider>& colliders, float cx, float cz,
                 int style, int floors, float width, float depth) {
    const float x0 = cx - width * 0.5f, x1 = cx + width * 0.5f;
    const float z0 = cz - depth * 0.5f, z1 = cz + depth * 0.5f;
    const float floorHeight = 3.1f;
    const float height = floorHeight * floors;
    const Material facade = style % 3 == 0 ? Material::Brick : Material::Limestone;
    Box(mesh, {x0, 0.0f, z0}, {x1, height, z1}, facade, 2.0f);
    colliders.push_back({x0 - 0.3f, x1 + 0.3f, z0 - 0.3f, z1 + 0.3f});

    // Cornice bands continue around the whole façade so side views retain architectural scale.
    for (int floor = 1; floor < floors; ++floor) {
        const float y = floor * floorHeight;
        Box(mesh, {x0 - 0.08f, y - 0.08f, z1 + 0.05f}, {x1 + 0.08f, y + 0.08f, z1 + 0.18f}, Material::Limestone, 0.5f);
        Box(mesh, {x0 - 0.08f, y - 0.08f, z0 - 0.18f}, {x1 + 0.08f, y + 0.08f, z0 - 0.05f}, Material::Limestone, 0.5f);
        Box(mesh, {x1 + 0.05f, y - 0.08f, z0 - 0.08f}, {x1 + 0.18f, y + 0.08f, z1 + 0.08f}, Material::Limestone, 0.5f);
        Box(mesh, {x0 - 0.18f, y - 0.08f, z0 - 0.08f}, {x0 - 0.05f, y + 0.08f, z1 + 0.08f}, Material::Limestone, 0.5f);
    }

    const int bays = std::max(2, static_cast<int>(width / 3.5f));
    const float windowWidth = std::min(1.35f, (width - 1.4f) / bays * 0.56f);
    for (int floor = 1; floor < floors; ++floor) {
        const float y = floor * floorHeight + 0.68f;
        for (int bay = 0; bay < bays; ++bay) {
            const float cell = width / bays;
            const float wx = x0 + cell * (bay + 0.5f) - windowWidth * 0.5f;
            const float h = 1.30f + 0.12f * ((style + bay) % 3);
            AddWindow(mesh, wx, y, z1, windowWidth, h, style == 1 && floor == 2 && bay == 1);
            AddWindow(mesh, wx, y, z0 - 0.28f, windowWidth, h, false);
        }
    }
    const int sideBays = std::max(2, static_cast<int>(depth / 3.4f));
    const float sideWidth = std::min(1.25f, (depth - 1.2f) / sideBays * 0.55f);
    for (int floor = 1; floor < floors; ++floor) {
        const float y = floor * floorHeight + 0.68f;
        for (int bay = 0; bay < sideBays; ++bay) {
            const float cell = depth / sideBays;
            const float wz = z0 + cell * (bay + 0.5f) - sideWidth * 0.5f;
            const float h = 1.30f + 0.10f * ((style + bay + floor) % 3);
            AddSideWindow(mesh, x1, y, wz, sideWidth, h, true);
            AddSideWindow(mesh, x0, y, wz, sideWidth, h, false);
        }
    }

    // Rusticated ground floor, recessed door, storefront glazing and a sign fascia.
    Box(mesh, {x0 - 0.08f, 0.10f, z1 + 0.08f}, {x1 + 0.08f, 0.50f, z1 + 0.26f}, Material::Limestone, 0.5f);
    Box(mesh, {x0 - 0.06f, height - 0.35f, z1 + 0.08f}, {x1 + 0.06f, height - 0.14f, z1 + 0.27f}, Material::Metal, 0.6f);
    const float doorX = cx - 0.52f;
    Box(mesh, {doorX - 0.12f, 0.0f, z1 + 0.12f}, {doorX + 1.00f, 2.32f, z1 + 0.28f}, Material::Metal, 0.25f);
    Quad(mesh, {doorX, 0.08f, z1 + 0.30f}, {doorX, 2.20f, z1 + 0.30f},
         {doorX + 0.76f, 2.20f, z1 + 0.30f}, {doorX + 0.76f, 0.08f, z1 + 0.30f}, Material::Wood, 0.8f, 2.0f);
    Box(mesh, {x0 + 0.45f, 0.48f, z1 + 0.12f}, {doorX - 0.32f, 2.55f, z1 + 0.18f}, Material::Glass, 0.8f);
    Box(mesh, {doorX + 1.15f, 0.48f, z1 + 0.12f}, {x1 - 0.45f, 2.55f, z1 + 0.18f}, Material::Glass, 0.8f);
    AddStorefrontAwning(mesh, x0 + 0.42f, doorX - 0.29f, z1, style);
    AddStorefrontAwning(mesh, doorX + 1.12f, x1 - 0.42f, z1, style + 1);
    Box(mesh, {x0 + 0.10f, 2.65f, z1 + 0.12f}, {x1 - 0.10f, 3.05f, z1 + 0.32f}, Material::Sign, 1.0f);
    if ((style & 1) != 0) {
        Box(mesh, {x0 + 0.10f, 3.0f, z1 + 0.22f}, {x1 - 0.10f, 3.16f, z1 + 1.12f}, Material::Wood, 0.6f);
    }

    Box(mesh, {x0 - 0.15f, height - 0.1f, z0 - 0.15f}, {x1 + 0.15f, height + 0.28f, z1 + 0.15f}, Material::Limestone, 0.4f);
    Box(mesh, {cx - 1.0f, height + 0.28f, cz - 0.8f}, {cx + 1.0f, height + 0.42f, cz + 0.8f}, Material::Metal, 0.5f);
    for (int fan = 0; fan < 2; ++fan) {
        const float fx = cx - 1.6f + fan * 3.2f;
        Box(mesh, {fx - 0.55f, height + 0.3f, cz - 0.6f}, {fx + 0.55f, height + 1.0f, cz + 0.6f}, Material::Metal, 0.45f);
        Box(mesh, {fx - 0.40f, height + 1.0f, cz - 0.42f}, {fx + 0.40f, height + 1.08f, cz + 0.42f}, Material::Metal, 0.3f);
    }
    if (floors >= 5) {
        Cylinder(mesh, {cx + 2.3f, height + 0.3f, cz}, {cx + 2.3f, height + 2.5f, cz}, 0.62f, 0.50f, Material::Metal, 12);
        Box(mesh, {cx + 1.6f, height + 2.4f, cz - 0.7f}, {cx + 3.0f, height + 2.55f, cz + 0.7f}, Material::Metal, 0.2f);
    }
}

void AddStreetLamp(Mesh& mesh, float x, float z) {
    Cylinder(mesh, {x, 0.12f, z}, {x, 5.5f, z}, 0.11f, 0.065f, Material::Metal, 8);
    Cylinder(mesh, {x, 5.25f, z}, {x + 1.0f, 5.25f, z}, 0.06f, 0.05f, Material::Metal, 8);
    Box(mesh, {x + 0.72f, 5.03f, z - 0.22f}, {x + 1.17f, 5.12f, z + 0.22f}, Material::Sign, 0.3f);
    Box(mesh, {x + 0.68f, 5.13f, z - 0.18f}, {x + 1.12f, 5.18f, z + 0.18f}, Material::Glass, 0.2f);
    Box(mesh, {x - 0.20f, 0.12f, z - 0.20f}, {x + 0.20f, 0.28f, z + 0.20f}, Material::Metal, 0.4f);
}

void AddTree(Mesh& mesh, float x, float z, int style) {
    const float trunkHeight = 2.8f + 0.25f * style;
    Cylinder(mesh, {x, 0.0f, z}, {x, trunkHeight, z}, 0.22f, 0.13f, Material::Wood, 8);
    Ellipsoid(mesh, {x, trunkHeight + 0.9f, z}, {1.4f, 1.75f, 1.25f}, Material::Foliage, 5, 8);
    Ellipsoid(mesh, {x - 0.75f, trunkHeight + 0.58f, z + 0.1f}, {0.84f, 1.0f, 0.9f}, Material::Foliage, 4, 7);
    Ellipsoid(mesh, {x + 0.72f, trunkHeight + 0.62f, z - 0.12f}, {0.9f, 1.03f, 0.92f}, Material::Foliage, 4, 7);
}

void AddBench(Mesh& mesh, float x, float z) {
    for (int slat = 0; slat < 4; ++slat) {
        const float zz = z - 0.34f + slat * 0.22f;
        Box(mesh, {x - 0.90f, 0.55f, zz}, {x + 0.90f, 0.67f, zz + 0.14f}, Material::Wood, 0.5f);
    }
    Box(mesh, {x - 0.92f, 0.98f, z - 0.44f}, {x + 0.92f, 1.10f, z - 0.25f}, Material::Wood, 0.6f);
    for (float dx : {-0.72f, 0.72f}) {
        Box(mesh, {x + dx - 0.07f, 0.08f, z - 0.12f}, {x + dx + 0.07f, 0.60f, z + 0.42f}, Material::Metal, 0.2f);
    }
}

void BuildInterior(Mesh& mesh) {
    Box(mesh, {-4.2f, -0.12f, -4.2f}, {4.2f, 0.02f, 4.2f}, Material::Wood, 1.0f);
    Quad(mesh, {-4.1f, 3.05f, -4.1f}, {-4.1f, 3.05f, 4.1f},
         {4.1f, 3.05f, 4.1f}, {4.1f, 3.05f, -4.1f}, Material::Limestone, 2.0f, 2.0f);
    Quad(mesh, {-4.1f, 0.02f, 4.1f}, {-4.1f, 3.05f, 4.1f},
         {4.1f, 3.05f, 4.1f}, {4.1f, 0.02f, 4.1f}, Material::Limestone, 2.0f, 1.0f);
    Quad(mesh, {-4.1f, 0.02f, -4.1f}, {-4.1f, 3.05f, -4.1f},
         {-0.72f, 3.05f, -4.1f}, {-0.72f, 0.02f, -4.1f}, Material::Limestone, 1.0f, 1.0f);
    Quad(mesh, {0.72f, 0.02f, -4.1f}, {0.72f, 3.05f, -4.1f},
         {4.1f, 3.05f, -4.1f}, {4.1f, 0.02f, -4.1f}, Material::Limestone, 1.0f, 1.0f);
    Quad(mesh, {-0.72f, 2.32f, -4.1f}, {-0.72f, 3.05f, -4.1f},
         {0.72f, 3.05f, -4.1f}, {0.72f, 2.32f, -4.1f}, Material::Limestone, 0.5f, 0.4f);
    Quad(mesh, {-4.1f, 0.02f, -4.1f}, {-4.1f, 3.05f, -4.1f},
         {-4.1f, 3.05f, 4.1f}, {-4.1f, 0.02f, 4.1f}, Material::Limestone, 2.0f, 1.0f);
    Quad(mesh, {4.1f, 0.02f, 4.1f}, {4.1f, 3.05f, 4.1f},
         {4.1f, 3.05f, -4.1f}, {4.1f, 0.02f, -4.1f}, Material::Limestone, 2.0f, 1.0f);
    Box(mesh, {-4.0f, 0.16f, 3.95f}, {4.0f, 0.45f, 4.0f}, Material::Wood, 0.5f);
    Box(mesh, {-4.0f, 2.85f, 3.95f}, {4.0f, 3.08f, 4.0f}, Material::Limestone, 0.4f);
    Box(mesh, {-0.78f, 0.0f, -4.02f}, {-0.68f, 2.35f, -3.90f}, Material::Wood, 0.2f);
    Box(mesh, {0.68f, 0.0f, -4.02f}, {0.78f, 2.35f, -3.90f}, Material::Wood, 0.2f);
    Box(mesh, {-0.70f, 0.02f, -4.00f}, {0.70f, 2.28f, -3.90f}, Material::Wood, 0.5f);
    Box(mesh, {-3.1f, 0.35f, -2.5f}, {-0.4f, 0.90f, -1.5f}, Material::Shirt, 0.7f);
    Box(mesh, {-3.0f, 0.90f, -2.45f}, {-0.5f, 1.55f, -2.2f}, Material::Shirt, 0.5f);
    Box(mesh, {-2.9f, 0.90f, -1.77f}, {-0.5f, 1.55f, -1.52f}, Material::Shirt, 0.5f);
    Box(mesh, {-0.3f, 0.38f, -0.7f}, {1.8f, 0.56f, 0.9f}, Material::Wood, 0.8f);
    for (int shelf = 0; shelf < 4; ++shelf) {
        Box(mesh, {2.25f, 0.30f + shelf * 0.48f, -2.8f}, {3.65f, 0.40f + shelf * 0.48f, -2.55f}, Material::Wood, 0.35f);
        for (int book = 0; book < 4; ++book) {
            const float bx = 2.35f + book * 0.30f;
            Box(mesh, {bx, 0.42f + shelf * 0.48f, -2.68f}, {bx + 0.18f, 0.73f + shelf * 0.48f, -2.58f},
                (book & 1) ? Material::Sign : Material::Metal, 0.12f);
        }
    }
    Cylinder(mesh, {2.6f, 0.18f, 2.7f}, {2.6f, 2.1f, 2.7f}, 0.055f, 0.045f, Material::Metal, 8);
    Ellipsoid(mesh, {2.6f, 2.18f, 2.7f}, {0.42f, 0.28f, 0.42f}, Material::Sign, 5, 8);
    Box(mesh, {-1.4f, 1.45f, 3.87f}, {0.7f, 2.55f, 3.92f}, Material::Wood, 0.5f);
    Box(mesh, {-1.25f, 1.60f, 3.95f}, {0.55f, 2.40f, 3.98f}, Material::Sign, 0.5f);
}

void AddPlayerSegment(Mesh& mesh, Vec3 root, float yaw, Vec3 a, Vec3 b,
                      float r0, float r1, Material material) {
    Cylinder(mesh, root + RotateByGameYaw(a, yaw), root + RotateByGameYaw(b, yaw), r0, r1, material, 9);
}

void PlayerFrontQuad(Mesh& mesh, Vec3 root, float yaw, float left, float bottom,
                     float right, float top, float frontZ, Material material) {
    Quad(mesh, root + RotateByGameYaw({left, bottom, frontZ}, yaw),
         root + RotateByGameYaw({left, top, frontZ}, yaw),
         root + RotateByGameYaw({right, top, frontZ}, yaw),
         root + RotateByGameYaw({right, bottom, frontZ}, yaw), material);
}

}  // namespace

CityWorld::CityWorld() { Build(); }

void CityWorld::Build() {
    chunks_.clear();
    staticMeshes_.clear();
    colliders_.clear();
    interiorColliders_.clear();
    interactables_.clear();
    inside_ = false;

    int style = 0;
    for (int iz = -1; iz <= 1; ++iz) {
        for (int ix = -1; ix <= 1; ++ix) {
            const float x = static_cast<float>(ix) * 36.0f;
            const float z = static_cast<float>(iz) * 36.0f;
            Chunk chunk;
            chunk.center = {x, 6.0f, z};
            chunk.radius = 31.0f;
            chunk.mesh.center = chunk.center;
            chunk.mesh.radius = chunk.radius;
            const int floors = 3 + ((ix * 3 + iz * 5 + 22) % 4);
            const float width = 15.0f + Hash01(ix, iz, 1) * 4.0f;
            const float depth = 15.0f + Hash01(ix, iz, 2) * 3.0f;
            AddBuilding(chunk.mesh, colliders_, x, z, style++, floors, width, depth);
            chunks_.push_back(std::move(chunk));
        }
    }

    Mesh roads;
    roads.center = {0.0f, 0.0f, 0.0f};
    roads.radius = 110.0f;
    Quad(roads, {-92.0f, -0.10f, -92.0f}, {-92.0f, -0.10f, 92.0f},
         {92.0f, -0.10f, 92.0f}, {92.0f, -0.10f, -92.0f}, Material::Asphalt, 18.0f, 18.0f);
    for (int lane = -2; lane <= 2; ++lane) {
        const float offset = lane * 36.0f;
        Box(roads, {offset - 6.0f, -0.015f, -92.0f}, {offset + 6.0f, 0.015f, 92.0f}, Material::Asphalt, 5.0f);
        Box(roads, {-92.0f, -0.015f, offset - 6.0f}, {92.0f, 0.015f, offset + 6.0f}, Material::Asphalt, 5.0f);
        for (int dash = -5; dash <= 5; ++dash) {
            const float start = dash * 15.0f + 2.0f;
            Box(roads, {offset - 0.06f, 0.018f, start}, {offset + 0.06f, 0.024f, start + 4.2f}, Material::RoadPaint, 0.04f);
            Box(roads, {start, 0.018f, offset - 0.06f}, {start + 4.2f, 0.024f, offset + 0.06f}, Material::RoadPaint, 0.04f);
        }
    }
    for (int ix = -1; ix <= 1; ++ix) {
        for (int iz = -1; iz <= 1; ++iz) {
            const float x = ix * 36.0f, z = iz * 36.0f;
            for (int side = -1; side <= 1; side += 2) {
                for (int stripe = 0; stripe < 6; ++stripe) {
                    const float d = (stripe - 2.5f) * 0.62f;
                    Box(roads, {x - 6.0f + d, 0.03f, z + side * 7.2f},
                        {x - 6.0f + d + 0.36f, 0.035f, z + side * 10.8f}, Material::RoadPaint, 0.12f);
                    Box(roads, {x + side * 7.2f, 0.03f, z - 6.0f + d},
                        {x + side * 10.8f, 0.035f, z - 6.0f + d + 0.36f}, Material::RoadPaint, 0.12f);
                }
            }
            Box(roads, {x - 12.3f, 0.01f, z - 12.3f}, {x + 12.3f, 0.05f, z - 11.0f}, Material::Paving, 1.2f);
            Box(roads, {x - 12.3f, 0.01f, z + 11.0f}, {x + 12.3f, 0.05f, z + 12.3f}, Material::Paving, 1.2f);
            Box(roads, {x - 12.3f, 0.01f, z - 11.0f}, {x - 11.0f, 0.05f, z + 11.0f}, Material::Paving, 1.2f);
            Box(roads, {x + 11.0f, 0.01f, z - 11.0f}, {x + 12.3f, 0.05f, z + 11.0f}, Material::Paving, 1.2f);
        }
    }
    chunks_.push_back({std::move(roads), {0.0f, 0.0f, 0.0f}, 110.0f});

    for (int ix = -1; ix <= 1; ++ix) {
        for (int iz = -1; iz <= 1; ++iz) {
            const float cx = ix * 36.0f, cz = iz * 36.0f;
            Mesh props;
            props.center = {cx, 2.0f, cz};
            props.radius = 27.0f;
            AddStreetLamp(props, cx - 11.4f, cz - 10.6f);
            AddStreetLamp(props, cx + 10.9f, cz + 10.5f);
            AddBench(props, cx - 9.2f, cz + 10.0f);
            AddTree(props, cx + 9.2f, cz - 9.8f, (ix + iz + 4) % 3);
            colliders_.push_back({cx + 8.0f, cx + 10.5f, cz - 11.0f, cz - 8.5f});
            colliders_.push_back({cx - 11.7f, cx - 11.1f, cz - 11.2f, cz - 10.0f});
            chunks_.push_back({std::move(props), {cx, 2.0f, cz}, 27.0f});
        }
    }
    Mesh shelter;
    shelter.center = {22.0f, 2.1f, 17.1f};
    shelter.radius = 4.0f;
    Box(shelter, {21.0f, 2.0f, 17.0f}, {24.0f, 4.2f, 17.25f}, Material::Sign, 0.8f);
    Box(shelter, {20.5f, 0.12f, 16.9f}, {20.8f, 3.2f, 17.3f}, Material::Metal, 0.2f);
    Box(shelter, {23.8f, 0.12f, 16.9f}, {24.1f, 3.2f, 17.3f}, Material::Metal, 0.2f);
    Box(shelter, {20.5f, 3.2f, 16.9f}, {24.1f, 3.35f, 17.3f}, Material::Metal, 0.4f);
    chunks_.push_back({std::move(shelter), {22.0f, 2.1f, 17.1f}, 4.0f});

    staticMeshes_.reserve(chunks_.size());
    for (Chunk& chunk : chunks_) {
        chunk.mesh.staticGeometry = true;
        staticMeshes_.push_back(&chunk.mesh);
    }

    BuildInterior(interior_);
    interior_.twoSided = true;
    interiorColliders_ = {
        {-3.15f, -0.35f, -2.58f, -1.42f},
        {-0.42f, 1.92f, -0.82f, 1.02f},
        {2.15f, 3.75f, -2.95f, -2.45f},
        {2.15f, 3.05f, 2.20f, 3.15f}
    };
    interior_.center = {0.0f, 1.5f, 0.0f};
    interior_.radius = 7.0f;
    doorPosition_ = {0.0f, 0.0f, 9.55f};
    interactables_.push_back({doorPosition_, 2.4f, "SQUARE: ENTER APARTMENT", InteractionKind::EnterInterior});
    interactables_.push_back({{0.0f, 0.0f, -3.35f}, 2.0f, "SQUARE: EXIT TO STREET", InteractionKind::ExitInterior});
    interactables_.push_back({{24.0f, 0.0f, 18.0f}, 2.0f, "SQUARE: INSPECT BUS STOP", InteractionKind::Inspect});
}

std::vector<const Mesh*> CityWorld::VisibleMeshes(Vec3 cameraPosition, Vec3 forward) const {
    std::vector<const Mesh*> visible;
    if (inside_) {
        visible.push_back(&interior_);
        return visible;
    }
    const Vec3 flatForward = Normalize({forward.x, 0.0f, forward.z});
    for (const Chunk& chunk : chunks_) {
        const Vec3 delta = chunk.center - cameraPosition;
        const float distance = Length(delta);
        if (distance > 112.0f) continue;
        const float horizontalDistance = sqrtf(delta.x * delta.x + delta.z * delta.z);
        if (horizontalDistance > chunk.radius + 0.1f) {
            const float angularRadius = asinf(Clamp(chunk.radius / horizontalDistance, 0.0f, 1.0f));
            const float centerDot = Dot(Normalize({delta.x, 0.0f, delta.z}), flatForward);
            const float minimumDot = cosf(0.84f + angularRadius);
            if (centerDot < minimumDot) continue;
        }
        visible.push_back(&chunk.mesh);
    }
    return visible;
}

Mesh CityWorld::BuildPlayerMesh(const Player& player) const {
    Mesh mesh;
    BuildPlayerMesh(player, mesh);
    return mesh;
}

void CityWorld::BuildPlayerMesh(const Player& player, Mesh& mesh, PlayerPose pose) const {
    mesh.triangles.clear();
    mesh.twoSided = true;
    mesh.center = player.position + Vec3{0.0f, 0.9f, 0.0f};
    mesh.radius = 1.25f;
    const Vec3 root{player.position.x, player.position.y, player.position.z};
    const float swing = pose == PlayerPose::Standing ? sinf(player.gait) * 0.42f : 0.0f;
    const float counter = pose == PlayerPose::Standing ? sinf(player.gait + kPi) * 0.42f : 0.0f;
    if (pose == PlayerPose::Standing) {
        AddPlayerSegment(mesh, root, player.yaw, {-0.20f, 0.72f, 0.0f}, {-0.19f + sinf(swing) * 0.08f, 0.37f, -cosf(swing) * 0.25f}, 0.14f, 0.11f, Material::Trousers);
        AddPlayerSegment(mesh, root, player.yaw, {-0.19f + sinf(swing) * 0.08f, 0.37f, -cosf(swing) * 0.25f}, {-0.19f + sinf(swing) * 0.11f, 0.11f, -cosf(swing) * 0.40f}, 0.11f, 0.075f, Material::Trousers);
        AddPlayerSegment(mesh, root, player.yaw, {0.20f, 0.72f, 0.0f}, {0.19f + sinf(counter) * 0.08f, 0.37f, -cosf(counter) * 0.25f}, 0.14f, 0.11f, Material::Trousers);
        AddPlayerSegment(mesh, root, player.yaw, {0.19f + sinf(counter) * 0.08f, 0.37f, -cosf(counter) * 0.25f}, {0.19f + sinf(counter) * 0.11f, 0.11f, -cosf(counter) * 0.40f}, 0.11f, 0.075f, Material::Trousers);
        AddPlayerSegment(mesh, root, player.yaw, {-0.19f, 0.12f, -0.30f}, {-0.19f, 0.10f, -0.02f}, 0.105f, 0.09f, Material::Shoes);
        AddPlayerSegment(mesh, root, player.yaw, {0.19f, 0.12f, -0.30f}, {0.19f, 0.10f, -0.02f}, 0.105f, 0.09f, Material::Shoes);
    } else {
        for (float side : {-1.0f, 1.0f}) {
            const Vec3 hip{side * 0.18f, 0.72f, 0.0f};
            const Vec3 knee = pose == PlayerPose::CarDriver
                ? Vec3{side * 0.20f, 0.62f, -0.36f} : Vec3{side * 0.36f, 0.48f, 0.28f};
            const Vec3 ankle = pose == PlayerPose::CarDriver
                ? Vec3{side * 0.21f, 0.34f, -0.39f} : Vec3{side * 0.32f, 0.22f, 0.20f};
            AddPlayerSegment(mesh, root, player.yaw, hip, knee, 0.14f, 0.12f, Material::Trousers);
            AddPlayerSegment(mesh, root, player.yaw, knee, ankle, 0.11f, 0.075f, Material::Trousers);
            AddPlayerSegment(mesh, root, player.yaw, ankle,
                ankle + Vec3{0.0f, -0.02f, pose == PlayerPose::CarDriver ? -0.20f : -0.12f},
                0.10f, 0.085f, Material::Shoes);
        }
    }

    auto torsoRing = [&](float y, float rx, float rz, float zShift, Material material) {
        constexpr int sides = 12;
        for (int i = 0; i < sides; ++i) {
            const float a0 = 2.0f * kPi * i / sides, a1 = 2.0f * kPi * (i + 1) / sides;
            Vec3 p0{rx * cosf(a0), y, zShift + rz * sinf(a0)};
            Vec3 p1{rx * cosf(a1), y, zShift + rz * sinf(a1)};
            Vec3 q0{rx * cosf(a0), y + 0.20f, zShift + rz * sinf(a0)};
            Vec3 q1{rx * cosf(a1), y + 0.20f, zShift + rz * sinf(a1)};
            Quad(mesh, root + RotateByGameYaw(p0, player.yaw), root + RotateByGameYaw(q0, player.yaw),
                 root + RotateByGameYaw(q1, player.yaw), root + RotateByGameYaw(p1, player.yaw), material, 0.08f, 0.2f);
        }
    };
    torsoRing(0.70f, 0.26f, 0.16f, 0.0f, Material::Shirt);
    torsoRing(0.90f, 0.32f, 0.17f, 0.0f, Material::Shirt);
    torsoRing(1.10f, 0.37f, 0.18f, 0.0f, Material::Shirt);
    torsoRing(1.30f, 0.31f, 0.16f, 0.0f, Material::Shirt);
    // Discrete tailoring details make the dark jacket legible at normal third-person scale.
    PlayerFrontQuad(mesh, root, player.yaw, -0.28f, 0.69f, 0.28f, 0.75f, -0.166f, Material::Metal);
    PlayerFrontQuad(mesh, root, player.yaw, -0.014f, 0.77f, 0.014f, 1.30f, -0.187f, Material::Metal);
    for (float side : {-1.0f, 1.0f}) {
        PlayerFrontQuad(mesh, root, player.yaw, side * 0.27f - 0.08f, 1.04f,
                        side * 0.27f + 0.08f, 1.19f, -0.187f, Material::Metal);
        Ellipsoid(mesh, root + RotateByGameYaw({side * 0.26f, 1.34f, -0.155f}, player.yaw),
                  {0.035f, 0.045f, 0.035f}, Material::Skin, 4, 6);
    }
    PlayerFrontQuad(mesh, root, player.yaw, -0.10f, 1.31f, -0.015f, 1.40f, -0.15f, Material::Limestone);
    PlayerFrontQuad(mesh, root, player.yaw, 0.015f, 1.31f, 0.10f, 1.40f, -0.15f, Material::Limestone);
    AddPlayerSegment(mesh, root, player.yaw, {0.0f, 1.30f, 0.0f}, {0.0f, 1.48f, 0.0f}, 0.105f, 0.09f, Material::Skin);
    Ellipsoid(mesh, root + RotateByGameYaw({0.0f, 1.70f, -0.015f}, player.yaw), {0.19f, 0.25f, 0.18f}, Material::Skin, 8, 12);
    Ellipsoid(mesh, root + RotateByGameYaw({0.0f, 1.84f, 0.025f}, player.yaw), {0.195f, 0.12f, 0.185f}, Material::Wood, 5, 12);
    Ellipsoid(mesh, root + RotateByGameYaw({0.0f, 1.70f, -0.185f}, player.yaw), {0.045f, 0.055f, 0.055f}, Material::Skin, 4, 8);
    for (float eyeX : {-0.065f, 0.065f}) {
        Ellipsoid(mesh, root + RotateByGameYaw({eyeX, 1.735f, -0.174f}, player.yaw), {0.018f, 0.018f, 0.012f}, Material::Metal, 3, 6);
    }
    for (int side : {-1, 1}) {
        const float phase = side < 0 ? swing : counter;
        const Vec3 shoulder{side * 0.32f, 1.25f, 0.0f};
        Vec3 elbow{side * 0.42f, 0.91f, -sinf(phase) * 0.22f};
        Vec3 hand{side * 0.43f, 0.63f, -sinf(phase) * 0.34f};
        if (pose == PlayerPose::CarDriver) {
            elbow = {side * 0.35f, 1.04f, -0.29f};
            hand = {side * 0.20f, 0.98f, -0.58f};
        } else if (pose == PlayerPose::MotorcycleRider) {
            elbow = {side * 0.39f, 1.18f, -0.36f};
            hand = {side * 0.47f, 1.05f, -0.74f};
        }
        AddPlayerSegment(mesh, root, player.yaw, shoulder, elbow, 0.12f, 0.095f, Material::Shirt);
        AddPlayerSegment(mesh, root, player.yaw, elbow, hand, 0.09f, 0.065f, Material::Skin);
        Ellipsoid(mesh, root + RotateByGameYaw(hand, player.yaw), {0.075f, 0.09f, 0.065f}, Material::Skin, 4, 8);
    }
    if (pose == PlayerPose::CarDriver) {
        // Compress the standing proportions into a seated torso while keeping the
        // head above the beltline so it reads through the car glazing.
        constexpr float verticalScale = 0.82f;
        constexpr float seatRise = 0.15f;
        for (Triangle& triangle : mesh.triangles) {
            for (Vertex& vertex : triangle.v)
                vertex.position.y = root.y + (vertex.position.y - root.y) * verticalScale + seatRise;
            triangle.center = (triangle.v[0].position + triangle.v[1].position + triangle.v[2].position) / 3.0f;
            triangle.normal = Cross(triangle.v[1].position - triangle.v[0].position,
                                    triangle.v[2].position - triangle.v[0].position);
        }
        mesh.center.y = root.y + 1.0f;
        mesh.radius = 1.35f;
    } else if (pose == PlayerPose::MotorcycleRider) {
        mesh.center.y = root.y + 1.05f;
        mesh.radius = 1.35f;
    }
}

bool CityWorld::MovePlayer(Player& player, Vec3 displacement) const {
    Vec3 candidate = player.position;
    const float radius = inside_ ? 0.28f : 0.34f;
    candidate.x += displacement.x;
    if (inside_) {
        candidate.x = Clamp(candidate.x, -3.65f, 3.65f);
        for (const Collider& collider : interiorColliders_) {
            const bool overlapZ = candidate.z + radius > collider.minZ && candidate.z - radius < collider.maxZ;
            const bool overlapX = candidate.x + radius > collider.minX && candidate.x - radius < collider.maxX;
            if (overlapZ && overlapX) candidate.x = player.position.x;
        }
    } else {
        candidate.x = Clamp(candidate.x, -88.0f, 88.0f);
        for (const Collider& collider : colliders_) {
            const bool overlapZ = candidate.z + radius > collider.minZ && candidate.z - radius < collider.maxZ;
            const bool overlapX = candidate.x + radius > collider.minX && candidate.x - radius < collider.maxX;
            if (overlapZ && overlapX) candidate.x = player.position.x;
        }
    }
    candidate.z += displacement.z;
    if (inside_) {
        candidate.z = Clamp(candidate.z, -3.55f, 3.65f);
        for (const Collider& collider : interiorColliders_) {
            const bool overlapX = candidate.x + radius > collider.minX && candidate.x - radius < collider.maxX;
            const bool overlapZ = candidate.z + radius > collider.minZ && candidate.z - radius < collider.maxZ;
            if (overlapX && overlapZ) candidate.z = player.position.z;
        }
    } else {
        candidate.z = Clamp(candidate.z, -88.0f, 88.0f);
        for (const Collider& collider : colliders_) {
            const bool overlapX = candidate.x + radius > collider.minX && candidate.x - radius < collider.maxX;
            const bool overlapZ = candidate.z + radius > collider.minZ && candidate.z - radius < collider.maxZ;
            if (overlapX && overlapZ) candidate.z = player.position.z;
        }
    }
    const bool moved = DistanceSquared(candidate, player.position) > 0.000001f;
    player.position = candidate;
    return moved;
}

size_t CityWorld::StaticTriangleCount() const {
    size_t count = interior_.triangles.size();
    for (const Chunk& chunk : chunks_) count += chunk.mesh.triangles.size();
    return count;
}

size_t CityWorld::GeometryStorageBytes() const {
    size_t bytes = interior_.triangles.capacity() * sizeof(Triangle);
    for (const Chunk& chunk : chunks_) bytes += chunk.mesh.triangles.capacity() * sizeof(Triangle);
    return bytes;
}

bool CityWorld::VehiclePositionClear(Vec3 position, float radius) const {
    if (inside_ || radius < 0.0f || position.x - radius < -88.0f || position.x + radius > 88.0f ||
        position.z - radius < -88.0f || position.z + radius > 88.0f) return false;
    for (const Collider& collider : colliders_) {
        if (position.x + radius > collider.minX && position.x - radius < collider.maxX &&
            position.z + radius > collider.minZ && position.z - radius < collider.maxZ) return false;
    }
    return true;
}

bool CityWorld::MoveVehicle(Vec3& position, Vec3 displacement, float radius) const {
    if (inside_ || radius <= 0.0f) return false;
    const Vec3 start = position;
    const float distance = std::max(fabsf(displacement.x), fabsf(displacement.z));
    const int steps = std::max(1, std::min(16, static_cast<int>(ceilf(distance / std::max(0.25f, radius * 0.45f)))));
    const Vec3 step = displacement / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        Vec3 candidate = position;
        candidate.x += step.x;
        if (VehiclePositionClear(candidate, radius)) position.x = candidate.x;
        candidate = position;
        candidate.z += step.z;
        if (VehiclePositionClear(candidate, radius)) position.z = candidate.z;
    }
    return DistanceSquared(start, position) > 0.000001f;
}

const Interactable* CityWorld::NearestInteractable(Vec3 position) const {
    const Interactable* closest = nullptr;
    float bestDistance = 1000000.0f;
    for (const Interactable& item : interactables_) {
        const bool active = inside_ ? item.kind == InteractionKind::ExitInterior
                                    : item.kind != InteractionKind::ExitInterior;
        if (!active) continue;
        const float distance = DistanceSquared(position, item.position);
        if (distance <= item.radius * item.radius && distance < bestDistance) {
            closest = &item;
            bestDistance = distance;
        }
    }
    return closest;
}

bool CityWorld::Activate(const Interactable* interactable, Player& player) {
    if (!interactable) return false;
    if (interactable->kind == InteractionKind::EnterInterior && !inside_) {
        inside_ = true;
        player.position = {0.0f, 0.0f, -2.45f};
        player.yaw = 0.0f;
        player.gait = 0.0f;
        return true;
    }
    if (interactable->kind == InteractionKind::ExitInterior && inside_) {
        inside_ = false;
        player.position = {0.0f, 0.0f, 14.0f};
        player.yaw = 0.0f;
        player.gait = 0.0f;
        return true;
    }
    return false;
}

Camera FollowCamera(const Player& player, float yaw, float pitch, float smoothX, float smoothZ) {
    const Vec3 target{player.position.x, player.position.y + 1.15f, player.position.z};
    const float horizontal = 5.4f * cosf(pitch);
    const Vec3 offset = FollowCameraOffset(yaw, horizontal, 2.2f + 5.4f * sinf(pitch));
    Camera camera;
    camera.position = {smoothX + offset.x, player.position.y + offset.y, smoothZ + offset.z};
    camera.forward = Normalize(target - camera.position);
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.verticalFov = 62.0f;
    return camera;
}

}  // namespace afterlife
