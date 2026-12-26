#include "kinds.glsl"

layout(location = 0) in vec2 place;
layout(location = 1) in vec2 world;
layout(location = 2) flat in ivec4 what;
layout(location = 3) flat in vec4 trait;
layout(location = 4) in float wisps_here;
layout(location = 5) flat in Air air;
layout(location = 9) flat in float pixel_meters;
layout(location = 10) in vec3 mist_here;
layout(location = 0) out vec4 result;

float across = (2.0 * gl_FragCoord.x - iResolution.x) / iResolution.y;

float noise_on_track(vec2 meters, float cell) { return smooth_noise(meters / cell, int(round(TRACK_METERS / cell))); }

float flowing_noise(vec2 p, int rows_in_a_loop) {
    p.y += iTime / LOOP_SECONDS * float(rows_in_a_loop);
    vec2 left = floor(p), f = p - left;
    ivec2 left_low = ivec2(int(left.x) + 4096, around_once(int(left.y), rows_in_a_loop));
    return between_corners(hash_of_corners(left_low, ENDLESS, rows_in_a_loop), f);
}

float below(float line, float y, float softness) { return smoothstep(-softness, softness, line - y); }

float within(float x, float half_width, float softness) { return smoothstep(-softness, softness, half_width - abs(x)); }

vec3 in_mist(vec3 color, float height) {
    float lying = air.fog * exp(-max(height - air.ground, 0.0) * air.per_fog_height) * (0.45 + 1.1 * wisps_here);
    return mix(mist_here, color, exp(-(air.far + lying) * param_mist));
}

vec4 lit(vec4 below_it, vec3 light) {
    vec3 faint = below_it.rgb + light * 0.16 * (below_it.a + 0.2);
    return vec4(mix(below_it.rgb + light, faint, iLight), below_it.a);
}

vec3 lamp_light(float whiter) { return mix(param_lamps, vec3(1.0, 0.93, 0.80), whiter); }

vec4 glow() {
    float x = place.x / trait.x, y = (place.y - PLAIN) / trait.y;
    float shape = pow(max(1.0 - x * x, 0.0), 2.0) * (y > 0.0 ? exp(-3.2 * y) * smoothstep(1.0, 0.6, y) : smoothstep(-0.5, 0.0, y));
    if (shape == 0.0) return vec4(0.0);
    return lit(vec4(0.0), param_lamps * 0.050 * trait.z * shape * min(param_villages, 1.2) * (0.5 + wisps(what.y, across)));
}

float coverage(vec2 q) {
    if (q.x <= 0.0 || q.x >= 1.0 || q.y <= 0.0 || q.y >= 1.0) return 0.0;
    vec2 uv = ((what.z < 3 ? vec2(what.z, 1) : vec2(what.z - 3, 0)) + q) / vec2(3.0, 2.0);
    float standing_in_grass = smoothstep(SPRITE_GROUND, trait.w, q.y) * smoothstep(0.0, 0.06, min(q.x, 1.0 - q.x));
    vec4 sprites = textureLod(iChannel0, uv, trait.y);
    return standing_in_grass * (what.w == 0 ? sprites.r : what.w == 1 ? sprites.g : sprites.b);
}

vec4 tree() {
    float smear = min(meters_of_motion_blur(), 12.0) * trait.x, cover = 0.0;
    int samples = int(trait.z);
    for (int i = 0; i < samples; i++) cover += coverage(world + vec2(((float(i) + 0.5) / trait.z - 0.5) * smear, 0.0));
    if (cover == 0.0) return vec4(0.0);
    return vec4(in_mist(ink(), place.y), 1.0) * min(1.12 * cover / trait.z, 1.0);
}

const float MIST_TILE_WIDTH = 8.0;

vec4 mist(int layer) {
    float t = place.y, k = screen_per_meter(layer), tiles = max(round(TRACK_METERS * k / MIST_TILE_WIDTH), 1.0);
    float along = (train() + across / k) / TRACK_METERS * tiles + 0.25 * sin(TAU * iTime / LOOP_SECONDS);
    float lumps = textureLod(iChannel1, vec2(along + 0.37 * float(layer), (layer == MOUNTAINS ? 0.25 : 0.08) * (2.0 * place.y - 1.0) + 0.29 * float(layer)), 0.0).r;
    float upper = 0.30 + 0.85 * lumps;
    float body = smoothstep(upper, upper - 0.45, t) * smoothstep(0.0, 0.25, t);
    float most = layer <= HILLS ? 0.42 : layer == HEDGES ? 0.24 : layer == MEADOWS ? 0.36 : 0.52;
    float amount = most * body * smoothstep(0.22, 0.75, lumps) * param_mist;
    return vec4(mist_here * mix(1.06, 1.015, iLight), 1.0) * min(amount, 0.92);
}

void draw(vec4 color) { result = vec4(color.rgb + grain(gl_FragCoord.xy) * color.a, color.a); }
