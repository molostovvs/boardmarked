layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec3 light;
layout(location = 2) flat out float ink;

const float TAU = 6.2831853, LOOP_SECONDS = 600.0;
const int BANDS = 3;
const float DEPTH_IN_FOCUS = 0.1, QUAD_RADIUS = 2.6;
const float WAY_TO_SEE_DIRECTION = 0.01, STROKE_LENGTH = 25.0, STROKE_WIDTH = 1.5, STROKES_OF_FULL_LENGTH = 36000.0;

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
    vec2 center = vec2(x, y_depth.x + mostly_small_offset(r.z)), along = vec2(1.0, 0.0);
    if (iLight > 0.0) along = normalize(vec2(WAY_TO_SEE_DIRECTION, y_and_depth_in_folded_band(x + WAY_TO_SEE_DIRECTION, r.y, float(gl_InstanceIndex % BANDS)).x - y_depth.x));

    float unit = iResolution.y / 1440.0, blur = abs(y_depth.y - DEPTH_IN_FOCUS) * 3.2;
    float radius = 0.85 + 0.5 * r.w + blur;
    float strength = (0.25 + 0.75 * r.z * r.z) * exp(1.1 * y_depth.y) * 1.5;
    vec2 size = vec2(QUAD_RADIUS * radius);
    light = param_color * strength / (radius * radius);
    ink = 0.0;
    if (iLight > 0.0) {
        float finer_when_many = sqrt(STROKES_OF_FULL_LENGTH / float(param_count));
        vec2 stroke = vec2(STROKE_LENGTH * (0.5 + r.w) * min(finer_when_many, 1.5), STROKE_WIDTH + 0.45 * blur);
        ink = iLight * min(0.55 * strength * finer_when_many * STROKE_WIDTH / stroke.y, 0.62);
        light = mix(light, param_color * ink, iLight);
        size = mix(size, stroke, iLight);
    }

    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 offset = corner * size * unit;
    vec2 pixel = center * 0.5 * iResolution.y + 0.5 * iResolution.xy + offset.x * along + offset.y * vec2(-along.y, along.x);
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
