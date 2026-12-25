#version 460
#extension GL_GOOGLE_include_directive : require
#include "terrain_grid.h"
// One vertex per (screen column, depth step); the wave is just 4 texture layers sliding over each other.
layout(binding = 0) uniform Frame { vec4 off[2]; };   // layer drift, in texture units, already wrapped to 0..1
layout(binding = 1) uniform sampler2D layers;
layout(binding = 2) uniform sampler2D smoothed;       // mip levels 4 and 5 of the layers
layout(binding = 3) uniform sampler2D spotTex;
layout(push_constant) uniform Size { vec2 res; };
layout(constant_id = 0) const int COLUMNS = COLS;
layout(location = 0) out vec3 v;   // brightness of a line, of the surface, facing; each varying slows every triangle

const float SIZE = 3072.0 * 0.06, F = 1500.0, CAMH = 11.0, HORIZON = -260.0;
const float ZN = 2.0, ZF = 140.0, YAW = radians(13.0);

float height(sampler2D t, vec2 uv, float lod) {
    return textureLod(t, uv - off[0].xy, lod).r + textureLod(t, uv - off[0].zw, lod).g
         + textureLod(t, uv - off[1].xy, lod).b + textureLod(t, uv - off[1].zw, lod).a;
}

void main() {
    ivec2 id = ivec2(min(gl_InstanceIndex * BAND + gl_VertexIndex % (BAND + 1), COLUMNS - 1), gl_VertexIndex / (BAND + 1));
    float s = res.y / 1440.0;                       // same framing on every monitor height
    float px = float(id.x) / float(COLUMNS - 1) * res.x;
    float z = ZN * pow(ZF / ZN, float(id.y) / float(ROWS - 1));
    float X = (px - res.x * 0.45) * z / (F * s);
    vec2 w = vec2(X * cos(YAW) + z * sin(YAW), -X * sin(YAW) + z * cos(YAW));
    vec2 uv = w / SIZE + 0.5;

    float h = height(layers, uv, 0.0);
    const float e = 1.0 / 1024.0;
    vec2 g = vec2(height(layers, uv + vec2(e, 0), 0.0), height(layers, uv + vec2(0, e), 0.0)) - h;
    // Ceiling on near terrain: a passing swell must not rise in front of the camera. It bends down next to
    // the camera, where the nearest row has to stay below the bottom of the screen.
    float cap = CAMH - 0.34 * z + 0.15 * pow(max(z - 12.0, 0.0), 2.0) - 1.75 * (1.0 - smoothstep(ZN, 6.0, z));
    // Heights above cap - KNEE are compressed, not cut, so a high hill keeps a round top; TOP lands on cap.
    const float KNEE = 2.0, TOP = 16.0;
    float x = max(h - cap + KNEE, 0.0), room = max(TOP - cap + KNEE, KNEE);
    float a = 1.0 / KNEE - 1.0 / room;
    float keep = 1.0 / ((1.0 + a * x) * (1.0 + a * x));
    h += x / (1.0 + a * x) - x;
    float y = (HORIZON + (CAMH - h) * F / z) * s;
    if (id.y == ROWS - 1) y = min(y, 0.0);          // so the terrain covers every pixel, whatever the swells do
    gl_Position = vec4((px / res.x * 2.0 - 1.0) * z, (y / res.y * 2.0 - 1.0) * z, 0.0, z);

    // lit here, not per pixel: all of it is smooth over a triangle
    vec3 n = normalize(vec3(-g * keep / (SIZE * e), 1.0));
    float cav = clamp((h - height(smoothed, uv, 0.3)) * 0.6 + 0.5, 0.0, 1.0);
    float lam = max(dot(n, normalize(vec3(-0.55, 0.45, 0.70))), 0.0);
    float fog = exp(-(z - 8.0) / 55.0), dim = 0.55 + 0.45 * cav;
    float spots = textureLod(spotTex, vec2(px, y) / res, 0.0).r;
    v = vec3(1.5 * (0.22 + 0.78 * pow(lam, 1.6)) * (0.35 + 0.65 * cav) * (0.25 + 0.75 * fog) * dim,
             0.09 * lam * lam * lam * pow(cav, 1.5) * fog * (0.4 + 1.6 * spots * spots) * dim,
             dot(n, normalize(vec3(-w, CAMH - h))));   // 0 on a ridge silhouette
}
