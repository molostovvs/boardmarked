#version 460
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
// The passes between the terrain and the composite. The constants select one, so each pipeline holds only its own code.
layout(constant_id = 0) const int MODE = 0;
layout(constant_id = 1) const float DX = 0.0;       // blur direction in texels
layout(constant_id = 2) const float DY = 0.0;
layout(constant_id = 3) const float SIGMA = 1.0;
const int SHRINK_SCENE = 0, SHRINK = 1, GAUSS = 2;   // else combine
layout(binding = 3) uniform sampler2D spotTex;
layout(set = 1, binding = 0) uniform sampler2D src;
layout(set = 1, binding = 1) uniform sampler2D sharp;   // combine: 1/4 size, unblurred
layout(set = 1, binding = 2) uniform sampler2D wide;    // combine: 1/16 size, blurred
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;

// 11-tap Gaussian in 7 fetches: a bilinear fetch between two texels weighs both
float blur() {
    vec2 t = vec2(DX, DY) / vec2(textureSize(src, 0));
    vec3 near = exp(-0.5 * vec3(1, 9, 25) / (SIGMA * SIGMA)), far = vec3(exp(-0.5 * vec2(4, 16) / (SIGMA * SIGMA)), 0);
    vec3 w = near + far, at = vec3(1, 3, 5) + far / w;
    float sum = texture(src, uv).r;
    for (int i = 0; i < 3; i++) sum += w[i] * (texture(src, uv + t * at[i]).r + texture(src, uv - t * at[i]).r);
    return sum / (1.0 + 2.0 * (w.x + w.y + w.z));
}

void main() {
    if (MODE == SHRINK_SCENE || MODE == SHRINK) {   // 4 x 4 texels to one
        vec2 t = 1.0 / vec2(textureSize(src, 0));
        vec4 mean = 0.25 * (texture(src, uv + t * vec2(-1, -1)) + texture(src, uv + t * vec2(1, -1))
                          + texture(src, uv + t * vec2(-1, 1)) + texture(src, uv + t * vec2(1, 1)));
        o = vec4(MODE == SHRINK_SCENE ? decode_light(mean) : mean.r);
        return;
    }
    if (MODE == GAUSS) {
        o = vec4(blur());
        return;
    }
    float spots = texture(spotTex, uv).r;
    spots *= spots;
    o.r = texture(sharp, uv).r * 1.6;                                               // out of focus terrain
    o.g = (blur() * 0.9 + texture(wide, uv).r * 1.3) * (0.3 + 0.7 * spots);         // light around bright terrain
}
