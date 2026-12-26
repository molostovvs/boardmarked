const int LIGHTS = 6;
const float TAU = 6.2831853, LOOP_SECONDS = 720.0;

float aspect() { return iResolution.x / iResolution.y; }
float turns(float count) { return TAU * count * iTime / LOOP_SECONDS; }

float random(uvec2 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;
    v.x += v.y * 1664525u;
    return float((v.x ^ (v.x >> 16u)) >> 8) / 16777216.0;
}

float noise(vec2 p) {
    vec2 cell = floor(p), f = p - cell;
    f = f * f * (3.0 - 2.0 * f);
    uvec2 k = uvec2(ivec2(cell) + 4096);
    return mix(mix(random(k), random(k + uvec2(1, 0)), f.x), mix(random(k + uvec2(0, 1)), random(k + uvec2(1, 1)), f.x), f.y);
}

float zoom() {
    const float WIDEST_PANE = 2.4;
    return aspect() > WIDEST_PANE ? aspect() / WIDEST_PANE : mix(0.72, 1.0, clamp(aspect() - 0.56, 0.0, 1.0));
}
vec2 on_window(vec2 pane) { return vec2(pane.x * zoom(), (pane.y + 1.0) * zoom() - 1.0); }
vec2 on_pane(vec2 window) { return vec2(window.x / zoom(), (window.y + 1.0) / zoom() - 1.0); }

vec2 doubled_angle(vec2 d) { return vec2(d.x * d.x - d.y * d.y, 2.0 * d.x * d.y); }

vec4 ice_texel(vec2 along, float brightness, float birth, float cover) { return vec4(doubled_angle(along) * brightness * 0.5 + 0.5, birth, 1.0) * cover; }

float upper_edge(float x) { return 0.42 + 0.22 * sin(x * 1.3 + 0.7) + 0.1 * sin(x * 3.7) + 0.05 * sin(x * 9.1); }
