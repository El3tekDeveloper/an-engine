layout(std430, binding = 0) buffer vertices_ssbo {
    Vertex vertices[];
};
layout(std430, binding = 1) buffer indices_ssbo {
    uint indices[];
};

uniform uint index_offset;
uniform mat4 model;
uniform mat4 camera;

uniform vec2 light_skew;
uniform float base_z;

void main()
{
    Vertex vertex = vertices[indices[gl_VertexID + index_offset]];
    vec4 world = model * vec4(vertex.position, 1.0);

    float height = max(world.z - base_z, 0.0);
    world.xy += light_skew * height;
    world.z = base_z;

    gl_Position = camera * world;
}
