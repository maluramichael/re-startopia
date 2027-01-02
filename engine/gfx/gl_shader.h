// Shaders of the OpenGL renderer (gfx/gl_renderer.cpp), GLSL 3.30, compiled when it starts. The frame has row 0 on top,
// so y points down in all of them. Colours leave as whole levels of 255, as the software rasteriser has them.
#pragma once

namespace startopia {

// A flat picture over the pixels of rect (x, y, width, height).
constexpr const char* kGlFlatVertex = R"glsl(
uniform vec2 size;
uniform ivec4 rect;
void main() {
    vec2 at = vec2(rect.xy + rect.zw * ivec2(gl_VertexID & 1, gl_VertexID >> 1));
    gl_Position = vec4(at / size * 2.0 - 1.0, 0.0, 1.0);
}
)glsl";

// In whole numbers like nearest_map (gfx/image.h): a pixel centre that falls on the border of two texels takes the
// same.
constexpr const char* kGlFlatPixel = R"glsl(
uniform ivec4 rect;
uniform bool opaque;  // else a texel without alpha is left out, whatever its colour
uniform sampler2D picture;
layout(location = 0) out vec4 pixel;
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy) - rect.xy;
    pixel = texelFetch(picture, (2 * at + 1) * textureSize(picture, 0) / (2 * rect.zw), 0);
    if (!opaque && pixel.a == 0.0) discard;
}
)glsl";

// place: x and y in pixels of the frame, depth from 0 to 1, 1 / distance.
constexpr const char* kGlSceneVertex = R"glsl(
layout(location = 0) in vec4 place;
layout(location = 1) in vec2 texture_at;
layout(location = 2) in vec3 corner_light;
uniform vec2 size;
out vec2 uv;
out vec3 light;
void main() {
    uv = texture_at;
    light = corner_light;
    // Divided by 1 / distance, so that texture and light are interpolated in perspective.
    gl_Position = vec4(place.xy / size * 2.0 - 1.0, place.z * 2.0 - 1.0, 1.0) / place.w;
}
)glsl";

constexpr const char* kGlScenePixel = R"glsl(
in vec2 uv;
in vec3 light;
uniform sampler2D picture;
uniform float mip_bias;
uniform float least_alpha;  // 0..255, a texel below it is left out
layout(location = 0) out vec4 pixel;
void main() {
    vec4 texel = floor(texture(picture, uv, mip_bias) * 255.0 + 0.5);
    if (texel.a < least_alpha) discard;
    // The software rasteriser cuts the fraction off; a light of 1 may arrive a little below it.
    pixel = vec4(floor(texel.rgb * light + 0.01), texel.a) / 255.0;
}
)glsl";

}  // namespace startopia
