#include "render/renderer.h"
#include "gl_utils.h"
#include "core/math/matrix4.h"
#include "core/math/vector2.h"
#include "resources/material.h"
#include "resources/opengl/gl_texture.h"
#include "resources/resource.h"
#include "resources/resource_manager.h"
#include "resources/mesh.h"
#include "resources/style_box.h"
#include "resources/vertex.h"
#include <glad/glad.h>
#include <algorithm>
#include <string>
#include <stb_image.h>
#include "render/gizmo.h"

struct GLContext {
    std::unordered_map<SDL_GLContext, GLuint> vaos;

    GLuint mesh_vbo_id;
    GLuint mesh_ibo_id;
    GLuint mesh_program_id;
    GLuint material_ubo_id;
    Material default_material;

    GLint camera_loc;
    GLint model_loc;
    GLint index_offset_loc;

    GLuint shadow_program_id;
    GLint shadow_camera_loc;
    GLint shadow_model_loc;
    GLint shadow_index_offset_loc;
    GLint shadow_light_skew_loc;
    GLint shadow_base_z_loc;
    GLint shadow_color_loc;

    GLuint sprite_program_id;
    GLint sprite_camera_loc;
    GLint sprite_model_loc;
    GLint sprite_uv_rect_loc;
    GLint sprite_transform_loc;
    GLint sprite_tint_loc;
    GLint sprite_nearest_loc;

    GLuint gizmo_program_id;
    GLint gizmo_camera_loc;
    GLint gizmo_rect_loc;
    GLint gizmo_line_thickness_loc;
    GLint gizmo_circle_segments_loc;
    GLint gizmo_color_loc;
    GLint gizmo_type_loc;
    
    GLuint stylebox_program_id;
    GLint stylebox_screen_loc;
    GLint stylebox_transform_loc;
    GLuint stylebox_ssbo_id;
};

static GLContext context;

static GLuint get_vao_for_current_context() {
    SDL_GLContext current = SDL_GL_GetCurrentContext();
    auto it = context.vaos.find(current);
    if (it != context.vaos.end())
        return it->second;

    GLuint vao;
    glGenVertexArrays(1, &vao);
    context.vaos[current] = vao;
    
    glEnable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_MULTISAMPLE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    return vao;
}

bool Renderer::init(BumpAllocator* transient_storage) {
    ResourceManager.get_registry<Texture>().set_factory(
        []{ return std::make_unique<GLTexture>(); }
    );

#if ENGINE_DEBUG_ENABLED
    glDebugMessageCallback(&gl_debug_callback, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glEnable(GL_DEBUG_OUTPUT);
#endif

    context.mesh_program_id = create_program("mesh.vert", "mesh.frag", {Vertex::get_gpu_handle(), Material::get_gpu_handle()}, *transient_storage);
    if (!context.mesh_program_id) return false;
    glUseProgram(context.mesh_program_id);

    glGenBuffers(1, &context.mesh_vbo_id);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, context.mesh_vbo_id);
    glBufferData(GL_SHADER_STORAGE_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);

    glGenBuffers(1, &context.mesh_ibo_id);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, context.mesh_ibo_id);
    glBufferData(GL_SHADER_STORAGE_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);

    glGenBuffers(1, &context.material_ubo_id);
    glBindBuffer(GL_UNIFORM_BUFFER, context.material_ubo_id);
    glBufferData(GL_UNIFORM_BUFFER, Material::gpu_size(), nullptr, GL_DYNAMIC_DRAW);
    glUniform1i(glGetUniformLocation(context.mesh_program_id, "texture_albedo"), MATERIAL_SLOT_ALBEDO);
    glUniform1i(glGetUniformLocation(context.mesh_program_id, "texture_normal"), MATERIAL_SLOT_NORMAL);
    glUniform1i(glGetUniformLocation(context.mesh_program_id, "texture_metalrough"), MATERIAL_SLOT_METALROUGH);
    glUniform1i(glGetUniformLocation(context.mesh_program_id, "texture_emissive"), MATERIAL_SLOT_EMISSIVE);

    context.camera_loc = glGetUniformLocation(context.mesh_program_id, "camera");
    context.model_loc = glGetUniformLocation(context.mesh_program_id, "model");
    context.index_offset_loc = glGetUniformLocation(context.mesh_program_id, "index_offset");

    context.shadow_program_id = create_program("shadow.vert", "shadow.frag", {Vertex::get_gpu_handle()}, *transient_storage);
    if (!context.shadow_program_id) return false;
    context.shadow_camera_loc = glGetUniformLocation(context.shadow_program_id, "camera");
    context.shadow_model_loc = glGetUniformLocation(context.shadow_program_id, "model");
    context.shadow_index_offset_loc = glGetUniformLocation(context.shadow_program_id, "index_offset");
    context.shadow_light_skew_loc = glGetUniformLocation(context.shadow_program_id, "light_skew");
    context.shadow_base_z_loc = glGetUniformLocation(context.shadow_program_id, "base_z");
    context.shadow_color_loc = glGetUniformLocation(context.shadow_program_id, "shadow_color");

    context.sprite_program_id = create_program("sprite.vert", "sprite.frag", {}, *transient_storage);
    if (!context.sprite_program_id) return false;
    glUseProgram(context.sprite_program_id);
    glUniform1i(glGetUniformLocation(context.sprite_program_id, "sprite_texture"), 0);

    context.sprite_camera_loc = glGetUniformLocation(context.sprite_program_id, "camera");
    context.sprite_model_loc = glGetUniformLocation(context.sprite_program_id, "model");
    context.sprite_uv_rect_loc = glGetUniformLocation(context.sprite_program_id, "uv_rect");
    context.sprite_transform_loc = glGetUniformLocation(context.sprite_program_id, "sprite_transform");
    context.sprite_tint_loc = glGetUniformLocation(context.sprite_program_id, "tint_color");
    context.sprite_nearest_loc = glGetUniformLocation(context.sprite_program_id, "nearest_filter");

    context.stylebox_program_id = create_program("stylebox.vert", "stylebox.frag", {StyleBox::get_gpu_handle()}, *transient_storage);
    if (!context.stylebox_program_id) return false;
    glUseProgram(context.stylebox_program_id);

    context.stylebox_screen_loc = glGetUniformLocation(context.stylebox_program_id, "u_screen_size");
    context.stylebox_transform_loc = glGetUniformLocation(context.stylebox_program_id, "u_box_transform");

    context.gizmo_program_id = create_program("gizmo.vert", "gizmo.frag", {}, *transient_storage);
    context.gizmo_camera_loc = glGetUniformLocation(context.gizmo_program_id, "u_camera");
    context.gizmo_rect_loc = glGetUniformLocation(context.gizmo_program_id, "u_rect");
    context.gizmo_line_thickness_loc = glGetUniformLocation(context.gizmo_program_id, "u_line_thickness");
    context.gizmo_circle_segments_loc = glGetUniformLocation(context.gizmo_program_id, "u_circle_segments");
    context.gizmo_color_loc = glGetUniformLocation(context.gizmo_program_id, "u_color");
    context.gizmo_type_loc = glGetUniformLocation(context.gizmo_program_id, "u_type");

    glGenBuffers(1, &context.stylebox_ssbo_id);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, context.stylebox_ssbo_id);
    glBufferData(GL_SHADER_STORAGE_BUFFER, StyleBox::gpu_size(), nullptr, GL_DYNAMIC_DRAW);

    initialized = true;
    return true;
}

void Renderer::render(ViewPort& viewport, RenderData& render_data) {
    if (!initialized || !viewport.target)
        return;

    glBindVertexArray(get_vao_for_current_context());

    RenderTarget* target = viewport.target;
    target->resize(viewport.width, viewport.height);
    target->bind();
    glViewport(viewport.x, viewport.y, viewport.width, viewport.height);

    glClearColor(
        render_data.clear_color.r,
        render_data.clear_color.g,
        render_data.clear_color.b,
        render_data.clear_color.a
    );
    glDepthMask(GL_TRUE);
    glStencilMask(0xFF);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    
    if (!render_data.camera) return;

    glUseProgram(context.mesh_program_id);
    glUniformMatrix4fv(context.camera_loc, 1, GL_TRUE, render_data.camera->matrix.data());
    
    const Mesh* last_uploaded_mesh = nullptr;

    auto upload_mesh = [&last_uploaded_mesh](const Mesh* mesh) {
        if (mesh == last_uploaded_mesh) return;

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, context.mesh_vbo_id);
        glBufferData(GL_SHADER_STORAGE_BUFFER,
            mesh->vertices.size() * sizeof(Vertex),
            nullptr, GL_STREAM_DRAW);
        glBufferData(GL_SHADER_STORAGE_BUFFER,
            mesh->vertices.size() * sizeof(Vertex),
            mesh->vertices.data(), GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, context.mesh_vbo_id);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, context.mesh_ibo_id);
        glBufferData(GL_SHADER_STORAGE_BUFFER,
            mesh->indices.size() * sizeof(uint32_t),
            nullptr, GL_STREAM_DRAW);
        glBufferData(GL_SHADER_STORAGE_BUFFER,
            mesh->indices.size() * sizeof(uint32_t),
            mesh->indices.data(), GL_STREAM_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, context.mesh_ibo_id);

        last_uploaded_mesh = mesh;
    };

    for (MeshInstance& instance : render_data.mesh_instances) {
        upload_mesh(instance.mesh);

        glUniformMatrix4fv(
            context.model_loc,
            1, GL_TRUE, instance.model.data()
        );

        for (const SubMesh& sub : instance.mesh->submeshes) {
            Material* mat_base = (sub.material_index < instance.materials.size())
                ? instance.materials[sub.material_index]
                : nullptr;

            Material* mat = mat_base
                ? static_cast<Material*>(mat_base)
                : &context.default_material;

            const char* gpu_start = reinterpret_cast<const char*>(mat) + offsetof(Material, albedo_factor);
            glBindBuffer(GL_UNIFORM_BUFFER, context.material_ubo_id);
            glBufferData(GL_UNIFORM_BUFFER, Material::gpu_size(), nullptr, GL_STREAM_DRAW);
            glBufferData(GL_UNIFORM_BUFFER, Material::gpu_size(), gpu_start, GL_STREAM_DRAW);
            glBindBufferBase(GL_UNIFORM_BUFFER, 2, context.material_ubo_id);

            bind_material(context.mesh_program_id, mat);

            glUniform1ui(context.index_offset_loc, sub.index_offset);
            glDrawArrays(GL_TRIANGLES, 0, sub.index_count);
        }
    }

    const ShadowSettings& shadow = render_data.shadow;
    bool any_caster = false;
    for (const MeshInstance& instance : render_data.mesh_instances)
        if (instance.casts_shadow) { any_caster = true; break; }

    if (shadow.enabled && any_caster) {
        glUseProgram(context.shadow_program_id);
        glUniformMatrix4fv(context.shadow_camera_loc, 1, GL_TRUE, render_data.camera->matrix.data());
        glUniform2f(context.shadow_light_skew_loc, shadow.light_skew.x, shadow.light_skew.y);
        glUniform4f(context.shadow_color_loc, shadow.color.r, shadow.color.g, shadow.color.b, shadow.color.a);

        glDepthMask(GL_FALSE);
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_EQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);

        for (const MeshInstance& instance : render_data.mesh_instances) {
            if (!instance.casts_shadow) continue;
            upload_mesh(instance.mesh);
            glUniformMatrix4fv(context.shadow_model_loc, 1, GL_TRUE, instance.model.data());
            glUniform1f(context.shadow_base_z_loc, instance.mesh->world_min_z(instance.model));
            for (const SubMesh& sub : instance.mesh->submeshes) {
                glUniform1ui(context.shadow_index_offset_loc, sub.index_offset);
                glDrawArrays(GL_TRIANGLES, 0, sub.index_count);
            }
        }

        glDisable(GL_STENCIL_TEST);
        glDepthMask(GL_TRUE);
    }

    if (!render_data.sprite_instances.empty()) {
        std::sort(render_data.sprite_instances.begin(), render_data.sprite_instances.end(),
            [](const SpriteInstance& a, const SpriteInstance& b) {
                return a.layer < b.layer;
            });

        glUseProgram(context.sprite_program_id);
        glUniformMatrix4fv(context.sprite_camera_loc, 1, GL_TRUE, render_data.camera->matrix.data());

        for (const SpriteInstance& sprite_instance : render_data.sprite_instances) {
            const Sprite* sprite = sprite_instance.sprite;
            if (!sprite || !sprite->is_valid()) continue;

            Vector2 uv_min, uv_max;
            sprite->get_region_uv(sprite_instance.region, uv_min, uv_max);

            Vector2 size = sprite->get_region_size(sprite_instance.region);
            Vector2 offset(-sprite->pivot.x * size.x, -sprite->pivot.y * size.y);
            
            if (sprite_instance.flip_x) { size.x = -size.x; offset.x = -offset.x; }
            if (sprite_instance.flip_y) { size.y = -size.y; offset.y = -offset.y; }

            glUniformMatrix4fv(context.sprite_model_loc, 1, GL_TRUE, sprite_instance.model.data());
            glUniform4f(context.sprite_uv_rect_loc, uv_min.x, uv_min.y, uv_max.x, uv_max.y);
            glUniform4f(context.sprite_transform_loc, offset.x, offset.y, size.x, size.y);
            glUniform4f(context.sprite_tint_loc,
                sprite_instance.color.r, sprite_instance.color.g,
                sprite_instance.color.b, sprite_instance.color.a);

            glUniform1i(context.sprite_nearest_loc,
                sprite->texture->get_filter() == TextureFilter::Nearest);

            sprite->texture->bind(0);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
    }

    if (!render_data.panel_instances.empty()) {
        glUseProgram(context.stylebox_program_id);
        glUniform2f(context.stylebox_screen_loc, viewport.width, viewport.height);

        for (const PanelInstance& panel_instance : render_data.panel_instances) {
            const StyleBox* panel = panel_instance.panel;
            if (!panel) continue;

            const char* gpu_start = reinterpret_cast<const char*>(panel) + offsetof(StyleBox, bg_color);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, context.stylebox_ssbo_id);
            glBufferData(GL_SHADER_STORAGE_BUFFER, StyleBox::gpu_size(), nullptr, GL_STREAM_DRAW);
            glBufferData(GL_SHADER_STORAGE_BUFFER, StyleBox::gpu_size(), gpu_start, GL_STREAM_DRAW);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, context.stylebox_ssbo_id);
            
            const Matrix4& mat = panel_instance.model;
            Vector2 position = Vector2(mat[0][3], mat[1][3]);
            Vector2 size = Vector2(
                std::sqrt(mat[0][0] * mat[0][0] +
                          mat[0][1] * mat[0][1] +
                          mat[0][2] * mat[0][2]),

                std::sqrt(mat[1][0] * mat[1][0] +
                          mat[1][1] * mat[1][1] +
                          mat[1][2] * mat[1][2])
            );
            
            glUniform4f(context.stylebox_transform_loc, position.x, position.y, size.x, size.y);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
    }
    
    const auto& gizmos = Gizmo::get_commands();
    if (!gizmos.empty() and Gizmo::is_visible) {
        glDisable(GL_DEPTH_TEST);
        glUseProgram(context.gizmo_program_id);
        glUniformMatrix4fv(context.gizmo_camera_loc, 1, GL_TRUE, render_data.camera->matrix.data());

        for (const GizmoCommand& cmd : gizmos) {
            std::visit([&](const auto& props) {
                using T = std::decay_t<decltype(props)>;
                if constexpr (std::is_same_v<T, Rect>) {
                    glUniform4f(context.gizmo_rect_loc, props.position.x, props.position.y, props.size.x, props.size.y);
                }
                else if constexpr (std::is_same_v<T, GizmoCommand::Line>) {
                    glUniform4f(context.gizmo_rect_loc, props.from.x, props.from.y, props.to.x, props.to.y);
                    glUniform1f(context.gizmo_line_thickness_loc, props.thickness);
                }
                else if constexpr (std::is_same_v<T, GizmoCommand::Circle>) {
                    glUniform4f(context.gizmo_rect_loc, props.pos.x, props.pos.y, props.radius, props.radius);
                    glUniform1f(context.gizmo_line_thickness_loc, props.thickness);
                    glUniform1i(context.gizmo_circle_segments_loc, props.segments);
                }
            }, cmd.props);
            glUniform4f(context.gizmo_color_loc, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a);

            switch (cmd.shape) {
                case GizmoShape::WireRect: {
                    glUniform1i(context.gizmo_type_loc, 0);
                    glDrawArrays(GL_LINE_LOOP, 0, 4);
                    break;
                }
                case GizmoShape::Rect: {
                    glUniform1i(context.gizmo_type_loc, 1);
                    glDrawArrays(GL_TRIANGLES, 0, 6);
                    break;
                }
                case GizmoShape::Line: {
                    glUniform1i(context.gizmo_type_loc, 2);
                    glDrawArrays(GL_TRIANGLES, 0, 6);
                    break;
                }
                case GizmoShape::WireCircle: {
                    const auto& circle = std::get<GizmoCommand::Circle>(cmd.props);
                    glUniform1i(context.gizmo_type_loc, 3);
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 2 * (circle.segments + 1));
                    break;
                }
                case GizmoShape::Circle: {
                    const auto& circle = std::get<GizmoCommand::Circle>(cmd.props);
                    glUniform1i(context.gizmo_type_loc, 4);
                    glDrawArrays(GL_TRIANGLE_FAN, 0, circle.segments + 2);
                    break;
                }
            }
        }
        glEnable(GL_DEPTH_TEST);
    }

    target->resolve();
    
    render_data.mesh_instances.clear();
    render_data.sprite_instances.clear();
    render_data.panel_instances.clear();
    Gizmo::clear();
}

void Renderer::destroy() {
    if (!initialized) return;

    glDeleteBuffers(1, &context.material_ubo_id);
    glDeleteBuffers(1, &context.mesh_vbo_id);
    glDeleteBuffers(1, &context.mesh_ibo_id);
    glDeleteBuffers(1, &context.stylebox_ssbo_id);

    for (auto& [ctx, vao] : context.vaos)
        glDeleteVertexArrays(1, &vao);
    context.vaos.clear();

    glDeleteProgram(context.mesh_program_id);
    glDeleteProgram(context.shadow_program_id);
    glDeleteProgram(context.sprite_program_id);
    glDeleteProgram(context.stylebox_program_id);
    glDeleteProgram(context.gizmo_program_id);

    initialized = false;
}
