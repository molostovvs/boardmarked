#version 430 core
// One vertex per (screen column, depth step); the wave is just 4 texture layers sliding over each other.
layout(binding = 0) uniform sampler2D layers;
uniform vec2 off[4];      // layer drift, in texture units, already wrapped to 0..1
uniform ivec2 grid;       // columns, depth steps
uniform vec2 res;
out vec3 vN;
out float vV, vZ, vCav, vFace;

const float SIZE = 3072.0 * 0.06, F = 1500.0, CAMH = 11.0, HORIZON = -260.0;
const float ZN = 2.0, ZF = 140.0, YAW = radians(13.0);

float height(vec2 uv, float lod) {
    return textureLod(layers, uv - off[0], lod).r + textureLod(layers, uv - off[1], lod).g
         + textureLod(layers, uv - off[2], lod).b + textureLod(layers, uv - off[3], lod).a;
}

void main() {
    ivec2 id = ivec2(gl_VertexID % grid.x, gl_VertexID / grid.x);
    float s = res.y / 1440.0;                       // same framing on every monitor height
    float px = float(id.x) / float(grid.x - 1) * res.x;
    float z = ZN * pow(ZF / ZN, float(id.y) / float(grid.y - 1));
    float X = (px - res.x * 0.45) * z / (F * s);
    vec2 w = vec2(X * cos(YAW) + z * sin(YAW), -X * sin(YAW) + z * cos(YAW));
    vec2 uv = w / SIZE + 0.5;

    float h = height(uv, 0.0);
    const float e = 1.0 / 1024.0;
    vec2 g = vec2(height(uv + vec2(e, 0), 0.0), height(uv + vec2(0, e), 0.0)) - h;
    // soft ceiling on near terrain: a passing swell must not rise in front of the camera
    float cap = CAMH - 0.34 * z + 0.15 * pow(max(z - 12.0, 0.0), 2.0);
    float keep = 1.0 / (1.0 + exp(min((h - cap) / 0.4, 60.0)));
    if (h > cap - 4.0) h = cap - 0.4 * log(1.0 + exp((cap - h) / 0.4));
    vN = vec3(-g * keep / (SIZE * e), 1.0);
    vCav = clamp((h - height(uv, 4.3)) * 0.6 + 0.5, 0.0, 1.0);
    vV = w.y;
    vFace = dot(normalize(vN), normalize(vec3(-w, CAMH - h)));   // 0 on a ridge silhouette
    vZ = z;

    float y = (HORIZON + (CAMH - h) * F / z) * s;
    gl_Position = vec4((px / res.x * 2.0 - 1.0) * z, (1.0 - y / res.y * 2.0) * z, z - 2.0 * ZN * 0.9, z);
}
