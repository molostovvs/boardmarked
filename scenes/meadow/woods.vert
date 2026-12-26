#include "distance.glsl"
layout(location = 0) out vec4 color;
layout(location = 1) out vec2 above;

const int FAR_WOODS = 0;
const float CROWNS = 110.0, COLUMNS_OF_A_CROWN = 3.0;

float tree_line(float x, float seed) {
    float grove = smoothstep(0.20, 0.72, smooth_noise(vec2(x * 1.7, seed)) + 0.25 * smooth_noise(vec2(x * 7.0, seed + 5.0)) - 0.12);
    float crowns = 0.55 + 0.25 * smooth_noise(vec2(x * 9.0, seed + 11.0)) + 0.16 * abs(sin(x * 31.0 + 5.0 * smooth_noise(vec2(x * 6.0, seed)))) + 0.09 * smooth_noise(vec2(x * CROWNS, seed + 13.0));
    return 0.10 + grove * crowns;
}

void main() {
    const float FOOT = -0.02;
    bool is_far = gl_InstanceIndex == FAR_WOODS;
    float x = float(gl_VertexIndex >> 1) / (CROWNS * COLUMNS_OF_A_CROWN) - aspect();
    if (x > aspect() + 1.0 / CROWNS) {
        gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
        return;
    }
    float edge = is_far ? 0.004 : 0.002, top = is_far ? 0.005 + 0.10 * tree_line(x + 4.0, 20.0) : 0.075 * tree_line(x, 40.0) - 0.006;
    float up = (gl_VertexIndex & 1) == 0 ? FOOT : top + edge;
    vec3 far_trees = mix(vec3(0.078, 0.100, 0.106), vec3(0.845, 0.850, 0.810), iLight), near_trees = mix(vec3(0.050, 0.066, 0.070), vec3(0.765, 0.780, 0.725), iLight);
    color = is_far ? vec4(far_trees, 0.8) : vec4(near_trees, 0.9);
    above = vec2(0.5 * (up - top) / edge, HORIZON + up - crest(x));
    gl_Position = on_screen(vec2(x, HORIZON + up));
}
