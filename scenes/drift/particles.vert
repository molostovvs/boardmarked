layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec3 light;

const float TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const int BANDS = 3;
const float DEPTH_IN_FOCUS = 0.1, QUAD_RADIUS = 2.6;

vec4 random(uint seed) {
    uvec4 v = uvec4(seed, seed + 71u, seed * 3u + 11u, seed * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzxy * v.wxyz;
        v ^= v >> 16u;
    }
    return vec4(v) / 4294967296.0;
}

float x_on_the_way_from_left_to_right(float start, float speed) {
    float whole_trips = 5.0 + floor(speed * 5.0), way = fract(start + whole_trips * iTime / LOOP_SECONDS);
    return (way * 2.0 - 1.0) * 1.12 * iResolution.x / iResolution.y;
}

vec2 y_and_depth_in_folded_band(float x, float lane, float band) {
    float t = iTime / LOOP_SECONDS * TAU, k = x + band * 1.7;
    float center = 0.34 * sin(k * 0.75 + t * 2.0 + band) + 0.16 * sin(k * 1.55 - t * 3.0 + 2.0 * band) + (band - 1.0) * 0.28;
    float width = 0.30 + 0.16 * sin(k * 0.9 - t * 2.0 + 1.3 * band);
    float fold = lane * TAU * 0.5 * (1.0 + 0.5 * sin(k * 0.6 + t * 3.0)) + 1.4 * sin(k * 0.8 - t * 2.0) + band;
    float y = center + width * cos(fold) + 0.10 * width * cos(3.0 * fold + k * 2.0 + t * 3.0);
    return vec2(y, sin(fold) * width * 2.2 + 0.25 * sin(k * 1.3 + t * 2.0));
}

float mostly_small_offset(float r) {
    float centered = r - 0.5;
    return 0.4 * centered * centered * centered;
}

void main() {
    vec4 r = random(uint(gl_InstanceIndex));
    float x = x_on_the_way_from_left_to_right(r.x, r.w);
    vec2 y_depth = y_and_depth_in_folded_band(x, r.y, float(gl_InstanceIndex % BANDS));
    vec2 center = vec2(x, y_depth.x + mostly_small_offset(r.z));

    float unit = iResolution.y / 1440.0, blur = abs(y_depth.y - DEPTH_IN_FOCUS) * 3.2;
    float radius = 0.85 + 0.5 * r.w + blur;
    float strength = (0.25 + 0.75 * r.z * r.z) * exp(1.1 * y_depth.y) * 1.5;
    light = param_color * strength / (radius * radius);

    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 pixel = center * 0.5 * iResolution.y + 0.5 * iResolution.xy + corner * QUAD_RADIUS * radius * unit;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
