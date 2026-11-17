uniform sampler2D sprite_texture;
uniform vec4 tint_color;
uniform vec4 uv_rect;
uniform bool nearest_filter;

layout(location = 0) out vec4 frag_color;

in vec2 texture_coords;

// Nearest filtering without the shimmering / jagged "crawling" edges that
// plain GL_NEAREST shows when a sprite rotates, moves by sub-pixel amounts or
// is drawn at a non-integer scale.
//
// Every texel stays a solid, sharp block; only the ~1 screen pixel wide seam
// between two texels is blended. The texture itself stays GL_NEAREST: the
// blend is done here with texelFetch, so no linear texture filtering is used.
vec4 fetch_premul(ivec2 p, ivec2 lo, ivec2 hi) {
    vec4 c = texelFetch(sprite_texture, clamp(p, lo, hi), 0);
    return vec4(c.rgb * c.a, c.a);
}

vec4 sample_nearest(vec2 uv) {
    vec2 size = vec2(textureSize(sprite_texture, 0));
    vec2 texel = uv * size;
    vec2 texels_per_pixel = fwidth(texel);

    // Minified (more than one texel per screen pixel): regular nearest + mipmaps.
    if (max(texels_per_pixel.x, texels_per_pixel.y) >= 1.0)
        return texture(sprite_texture, uv);

    texels_per_pixel = max(texels_per_pixel, vec2(1e-5));

    // Closest boundary between texels and how far across it this pixel is,
    // measured in screen pixels. Far from the seam the weight is exactly 0 or 1.
    vec2 seam = floor(texel + 0.5);
    vec2 w = clamp((texel - seam) / texels_per_pixel, -0.5, 0.5) + 0.5;

    // Never read outside this sprite's region (atlas neighbours bleeding in).
    vec2 rmin = min(uv_rect.xy, uv_rect.zw) * size;
    vec2 rmax = max(uv_rect.xy, uv_rect.zw) * size;
    ivec2 lo = clamp(ivec2(round(rmin)), ivec2(0), ivec2(size) - 1);
    ivec2 hi = clamp(ivec2(round(rmax)) - 1, lo, ivec2(size) - 1);

    ivec2 p = ivec2(seam) - 1;
    vec4 a = fetch_premul(p,               lo, hi);
    vec4 b = fetch_premul(p + ivec2(1, 0), lo, hi);
    vec4 c = fetch_premul(p + ivec2(0, 1), lo, hi);
    vec4 d = fetch_premul(p + ivec2(1, 1), lo, hi);

    // Premultiplied blend so transparent texels don't darken the edges.
    vec4 col = mix(mix(a, b, w.x), mix(c, d, w.x), w.y);
    return col.a > 0.0 ? vec4(col.rgb / col.a, col.a) : vec4(0.0);
}

void main()
{
    vec4 color = nearest_filter
        ? sample_nearest(texture_coords)
        : texture(sprite_texture, texture_coords);
    color *= tint_color;
    if (color.a <= 0.001) discard;
    frag_color = color;
}
