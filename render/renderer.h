#pragma once
#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/memory/bump_allocator.h"
#include "resources/mesh.h"
#include "resources/sprite.h"
#include <vector>
#include "resources/style_box.h"
#include "viewport.h"

enum class ShaderType {
    Fragment,
    Vertex
};

struct ShadowSettings {
    bool enabled = true;
    Vector2 light_skew = Vector2(0.3f, -0.24f);
    Color color = Color(0.0f, 0.0f, 0.0f, 0.5f);
};

struct RenderData {
    Color clear_color = Color::Red;
    CameraData* camera = nullptr;
    ShadowSettings shadow;
    
    std::vector<MeshInstance> mesh_instances;
    std::vector<SpriteInstance> sprite_instances;
    std::vector<PanelInstance> panel_instances;

    void clear() {
        mesh_instances.clear();
        sprite_instances.clear();
        panel_instances.clear();
    }
};

class Renderer {
public:
    Renderer() {}
    ~Renderer() { destroy(); }
 
    bool init(BumpAllocator* transient_storage);
    void render(ViewPort& viewport, RenderData& render_data);
    void destroy();
 
    bool is_valid() const { return initialized; }
 
private:
    bool initialized = false;
};
