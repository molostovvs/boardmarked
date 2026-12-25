#version 460
#extension GL_GOOGLE_include_directive : require
#include "grid.h"
// One vertex per (screen column, depth step); the wave is just 4 texture layers sliding over each other.
layout(binding = 0) uniform Frame { vec4 off[2]; };   // layer drift, in texture units, already wrapped to 0..1
layout(binding = 1) uniform sampler2D layers;
layout(binding = 2) uniform sampler2D smoothed;       // mip levels 4 and 5 of the layers
layout(push_constant) uniform Size { vec2 res; };
layout(location = 0) out vec4 v;   // surface slope (xy), cavity, facing; each further varying slows every triangle

const float SIZE = 3072.0 * 0.06, F = 1500.0, CAMH = 11.0, HORIZON = -260.0;
const float ZN = 2.0, ZF = 140.0, YAW = radians(13.0);

float height(sampler2D t, vec2 uv, float lod) {
    return textureLod(t, uv - off[0].xy, lod).r + textureLod(t, uv - off[0].zw, lod).g
         + textureLod(t, uv - off[1].xy, lod).b + textureLod(t, uv - off[1].zw, lod).a;
}

void main() {
    ivec2 id = ivec2(min(gl_InstanceIndex * BAND + gl_VertexIndex % (BAND + 1), COLS - 1), gl_VertexIndex / (BAND + 1));
    float s = res.y / 1440.0;                       // same framing on every monitor height
    float px = float(id.x) / float(COLS - 1) * res.x;
    float z = ZN * pow(ZF / ZN, float(id.y) / float(ROWS - 1));
    float X = (px - res.x * 0.45) * z / (F * s);
    vec2 w = vec2(X * cos(YAW) + z * sin(YAW), -X * sin(YAW) + z * cos(YAW));
    vec2 uv = w / SIZE + 0.5;

    float h = height(layers, uv, 0.0);
    const float e = 1.0 / 1024.0;
    vec2 g = vec2(height(layers, uv + vec2(e, 0), 0.0), height(layers, uv + vec2(0, e), 0.0)) - h;
    // soft ceiling on near terrain: a passing swell must not rise in front of the camera
    float cap = CAMH - 0.34 * z + 0.15 * pow(max(z - 12.0, 0.0), 2.0);
    float keep = 1.0 / (1.0 + exp(min((h - cap) / 0.4, 60.0)));
    if (h > cap - 4.0) h = cap - 0.4 * log(1.0 + exp((cap - h) / 0.4));
    vec3 n = vec3(-g * keep / (SIZE * e), 1.0);
    v = vec4(n.xy, clamp((h - height(smoothed, uv, 0.3)) * 0.6 + 0.5, 0.0, 1.0),
             dot(normalize(n), normalize(vec3(-w, CAMH - h))));   // 0 on a ridge silhouette

    float y = (HORIZON + (CAMH - h) * F / z) * s;
    gl_Position = vec4((px / res.x * 2.0 - 1.0) * z, (y / res.y * 2.0 - 1.0) * z, 0.0, z);
}
