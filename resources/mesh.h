#pragma once
#include "core/math/matrix4.h"
#include "resources/material.h"
#include "resources/vertex.h"
#include "resources/resource_manager.h"
#include "resources/resource.h"
#include <algorithm>
#include <array>
#include <map>
#include <sstream>
#include <string>
#include <cstdint>
#include <limits>
#include <filesystem>
#include <vector>

struct SubMesh {
    uint32_t index_offset = 0;
    uint32_t index_count = 0;
    uint32_t material_index = 0;
};

struct Mesh : Resource {
public:
    static Mesh Cube;
    static Mesh Sphere;
    static Mesh Capsule;

    explicit Mesh(std::string name, std::vector<Vertex> vertices, std::vector<uint32_t> indices, std::vector<SubMesh> submeshes = {})
        : name(name), vertices(vertices), indices(indices), submeshes(submeshes) {
        finalize();
    }

    Mesh() = default;
    ~Mesh() {};

    bool load(const std::string& file_path) {
        if (const Mesh* source = find_builtin(file_path)) {
            *this = *source;
            return true;
        }

        bool ok = file_path.ends_with(".obj") ? load_obj(file_path) : Resource::load(file_path);
        if (!ok) return false;

        path = file_path;
        finalize();
        return true;
    }

    resource_file::TextFields text_fields() const {
        auto* self = const_cast<Mesh*>(this);
        return {
            { "name",      get_type<std::string>(),           &self->name },
            { "vertices",  get_type<std::vector<Vertex>>(),   &self->vertices },
            { "indices",   get_type<std::vector<uint32_t>>(), &self->indices },
            { "submeshes", get_type<std::vector<SubMesh>>(),  &self->submeshes },
        };
    }

    bool from_inline(std::string_view text) {
        if (!Resource::from_inline(text)) return false;
        finalize();
        return true;
    }

    std::string name;

    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<SubMesh> submeshes;

    float bounding_radius = 0.0f;
    Vector3 bounds_min = Vector3::Zero;
    Vector3 bounds_max = Vector3::Zero;

    // Lowest world-space z of the mesh's bounding box under `model`.
    float world_min_z(const Matrix4& model) const {
        float min_z = std::numeric_limits<float>::max();
        for (int i = 0; i < 8; i++) {
            Vector3 corner(
                (i & 1) ? bounds_max.x : bounds_min.x,
                (i & 2) ? bounds_max.y : bounds_min.y,
                (i & 4) ? bounds_max.z : bounds_min.z);
            min_z = std::min(min_z, model.transform_point(corner).z);
        }
        return min_z;
    }

private:
    static const Mesh* find_builtin(const std::string& file_path) {
        if (file_path == "mesh://cube") return &Cube;
        if (file_path == "mesh://sphere") return &Sphere;
        if (file_path == "mesh://capsule") return &Capsule;
        return nullptr;
    }

    static Mesh builtin(std::string builtin_path, Mesh mesh) {
        mesh.path = std::move(builtin_path);
        return mesh;
    }

    void finalize() {
        if (submeshes.empty() && !indices.empty()) {
            submeshes.push_back({
                .index_offset = 0,
                .index_count = (uint32_t)indices.size(),
                .material_index = 0
            });
        }

        bounding_radius = 0.0f;
        bounds_min = vertices.empty() ? Vector3::Zero : vertices[0].position;
        bounds_max = bounds_min;
        for (const Vertex& vertex : vertices) {
            bounding_radius = std::max(bounding_radius, vertex.position.length());
            bounds_min = Vector3(std::min(bounds_min.x, vertex.position.x), std::min(bounds_min.y, vertex.position.y), std::min(bounds_min.z, vertex.position.z));
            bounds_max = Vector3(std::max(bounds_max.x, vertex.position.x), std::max(bounds_max.y, vertex.position.y), std::max(bounds_max.z, vertex.position.z));
        }
    }

    bool load_obj(const std::string& file_path) {
        if (!IO::exists(file_path)) {
            LOG_ERROR("Mesh file '{}' does not exist", file_path);
            return false;
        }

        std::vector<Vector3> positions, normals;
        std::vector<Vector2> uvs;
        std::map<std::array<int, 3>, uint32_t> unique;
        std::map<std::string, uint32_t> materials;

        vertices.clear();
        indices.clear();
        submeshes.clear();
        name = std::filesystem::path(file_path).stem().string();

        auto close_submesh = [&]() {
            if (!submeshes.empty()) submeshes.back().index_count = (uint32_t)indices.size() - submeshes.back().index_offset;
        };
        auto resolve_index = [](int index, size_t count) {
            return index < 0 ? (int)count + index : index - 1;
        };

        std::istringstream in(IO::read_file(file_path));
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream words(line);
            std::string tag;
            words >> tag;

            if (tag == "v") {
                Vector3 p; words >> p.x >> p.y >> p.z; positions.push_back(p);
            } else if (tag == "vn") {
                Vector3 n; words >> n.x >> n.y >> n.z; normals.push_back(n);
            } else if (tag == "vt") {
                Vector2 t; words >> t.x >> t.y; uvs.push_back(t);
            } else if (tag == "usemtl") {
                std::string material; words >> material;
                auto [it, added] = materials.emplace(material, (uint32_t)materials.size());
                close_submesh();
                submeshes.push_back({ .index_offset = (uint32_t)indices.size(), .index_count = 0, .material_index = it->second });
            } else if (tag == "f") {
                std::vector<uint32_t> face;
                std::string corner;
                while (words >> corner) {
                    std::array<int, 3> key = { -1, -1, -1 };
                    std::istringstream parts(corner);
                    std::string part;
                    for (int i = 0; i < 3 && std::getline(parts, part, '/'); ++i)
                        if (!part.empty()) key[i] = std::stoi(part);

                    key[0] = resolve_index(key[0], positions.size());
                    key[1] = key[1] == -1 ? -1 : resolve_index(key[1], uvs.size());
                    key[2] = key[2] == -1 ? -1 : resolve_index(key[2], normals.size());
                    if (key[0] < 0 || key[0] >= (int)positions.size()) {
                        LOG_ERROR("Mesh '{}': face index out of range", file_path);
                        return false;
                    }

                    auto [it, added] = unique.emplace(key, (uint32_t)vertices.size());
                    if (added) {
                        Vertex vertex;
                        vertex.position = positions[key[0]];
                        if (key[1] >= 0 && key[1] < (int)uvs.size()) vertex.uv = uvs[key[1]];
                        if (key[2] >= 0 && key[2] < (int)normals.size()) vertex.normal = normals[key[2]];
                        vertices.push_back(vertex);
                    }
                    face.push_back(it->second);
                }
                for (size_t i = 1; i + 1 < face.size(); ++i) {
                    indices.push_back(face[0]);
                    indices.push_back(face[i]);
                    indices.push_back(face[i + 1]);
                }
            }
        }
        close_submesh();

        if (indices.empty()) {
            LOG_ERROR("Mesh '{}' has no faces", file_path);
            return false;
        }
        return true;
    }
};

struct MeshInstance {
    const Mesh* mesh = &Mesh::Cube;
    Matrix4 model = Matrix4::Identity;
    std::vector<Material*> materials = {};
    bool casts_shadow = false;
};

inline Mesh Mesh::Cube = Mesh::builtin("mesh://cube", Mesh(
    "Cube",
    {
        // Front  (normal  0, 0, 1)
        {{ -0.5f, -0.5f,  0.5f }, { 0,0,1 }, { 0,0 }},
        {{  0.5f, -0.5f,  0.5f }, { 0,0,1 }, { 1,0 }},
        {{  0.5f,  0.5f,  0.5f }, { 0,0,1 }, { 1,1 }},
        {{ -0.5f,  0.5f,  0.5f }, { 0,0,1 }, { 0,1 }},
        // Back   (normal  0, 0,-1)
        {{  0.5f, -0.5f, -0.5f }, { 0,0,-1 }, { 0,0 }},
        {{ -0.5f, -0.5f, -0.5f }, { 0,0,-1 }, { 1,0 }},
        {{ -0.5f,  0.5f, -0.5f }, { 0,0,-1 }, { 1,1 }},
        {{  0.5f,  0.5f, -0.5f }, { 0,0,-1 }, { 0,1 }},
        // Left   (normal -1, 0, 0)
        {{ -0.5f, -0.5f, -0.5f }, { -1,0,0 }, { 0,0 }},
        {{ -0.5f, -0.5f,  0.5f }, { -1,0,0 }, { 1,0 }},
        {{ -0.5f,  0.5f,  0.5f }, { -1,0,0 }, { 1,1 }},
        {{ -0.5f,  0.5f, -0.5f }, { -1,0,0 }, { 0,1 }},
        // Right  (normal  1, 0, 0)
        {{  0.5f, -0.5f,  0.5f }, { 1,0,0 }, { 0,0 }},
        {{  0.5f, -0.5f, -0.5f }, { 1,0,0 }, { 1,0 }},
        {{  0.5f,  0.5f, -0.5f }, { 1,0,0 }, { 1,1 }},
        {{  0.5f,  0.5f,  0.5f }, { 1,0,0 }, { 0,1 }},
        // Top    (normal  0, 1, 0)
        {{ -0.5f,  0.5f,  0.5f }, { 0,1,0 }, { 0,0 }},
        {{  0.5f,  0.5f,  0.5f }, { 0,1,0 }, { 1,0 }},
        {{  0.5f,  0.5f, -0.5f }, { 0,1,0 }, { 1,1 }},
        {{ -0.5f,  0.5f, -0.5f }, { 0,1,0 }, { 0,1 }},
        // Bottom (normal  0,-1, 0)
        {{ -0.5f, -0.5f, -0.5f }, { 0,-1,0 }, { 0,0 }},
        {{  0.5f, -0.5f, -0.5f }, { 0,-1,0 }, { 1,0 }},
        {{  0.5f, -0.5f,  0.5f }, { 0,-1,0 }, { 1,1 }},
        {{ -0.5f, -0.5f,  0.5f }, { 0,-1,0 }, { 0,1 }},
    },
    {
         0,  1,  2,   0,  2,  3,
         4,  5,  6,   4,  6,  7,
         8,  9, 10,   8, 10, 11,
        12, 13, 14,  12, 14, 15,
        16, 17, 18,  16, 18, 19,
        20, 21, 22,  20, 22, 23,
    }
));

inline Mesh Mesh::Sphere = []() {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    const float radius = 0.5f;
    const int stacks = 32;   // latitude
    const int slices = 32;   // longitude

    for (int i = 0; i <= stacks; i++) {
        float v = (float)i / stacks;
        float phi = v * M_PI; // 0 → PI

        for (int j = 0; j <= slices; j++) {
            float u = (float)j / slices;
            float theta = u * M_PI * 2.0f; // 0 → 2PI

            float x = sin(phi) * cos(theta);
            float y = cos(phi);
            float z = sin(phi) * sin(theta);

            Vector3 pos = { x * radius, y * radius, z * radius };
            Vector3 normal = Vector3(x, y, z).normalized();
            Vector2 uv = { u, v };

            Vertex v = Vertex(pos, normal, uv);
            vertices.push_back(v);
        }
    }

    for (int i = 0; i < stacks; i++) {
        for (int j = 0; j < slices; j++) {

            int first = i * (slices + 1) + j;
            int second = first + slices + 1;

            indices.push_back(first);
            indices.push_back(second);
            indices.push_back(first + 1);

            indices.push_back(second);
            indices.push_back(second + 1);
            indices.push_back(first + 1);
        }
    }

    return builtin("mesh://sphere", Mesh("Sphere", vertices, indices));
}();

inline Mesh Mesh::Capsule = []() {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    const float radius     = 0.5f;
    const float cylHeight  = 1.0f;
    const int   slices     = 32;
    const int   hemiStacks = 8;

    const float halfH = cylHeight * 0.5f;
    const int   totalRings = 2 * hemiStacks + 2;

    for (int i = 0; i < totalRings; i++) {
        float phi;
        float yOff;

        if (i <= hemiStacks) {
            phi  = (static_cast<float>(i) / hemiStacks) * (float)(M_PI * 0.5);
            yOff = halfH;
        } else {
            int j = i - (hemiStacks + 1);
            phi  = (float)(M_PI * 0.5) + (static_cast<float>(j) / hemiStacks) * (float)(M_PI * 0.5);
            yOff = -halfH;
        }

        float v = static_cast<float>(i) / (totalRings - 1);

        for (int j = 0; j <= slices; j++) {
            float u = static_cast<float>(j) / slices;
            float theta = u * (float)(M_PI * 2.0);

            float sx = sin(phi) * cos(theta);
            float sy = cos(phi);
            float sz = sin(phi) * sin(theta);

            Vector3 pos    = { sx * radius, sy * radius + yOff, sz * radius };
            Vector3 normal = Vector3(sx, sy, sz).normalized();
            Vector2 uv     = { u, v };

            Vertex v = Vertex(pos, normal, uv);
            vertices.push_back(v);
        }
    }

    for (int i = 0; i < totalRings - 1; i++) {
        for (int j = 0; j < slices; j++) {
            int first  = i * (slices + 1) + j;
            int second = first + slices + 1;

            indices.push_back(first);
            indices.push_back(second);
            indices.push_back(first + 1);

            indices.push_back(second);
            indices.push_back(second + 1);
            indices.push_back(first + 1);
        }
    }

    return builtin("mesh://capsule", Mesh("Capsule", vertices, indices));
}();
