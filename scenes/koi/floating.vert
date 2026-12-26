layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 state;

const int PADS = 9;
const float SMALLEST_PAD = 0.075, LARGEST_PAD = 0.200, SHADOW_ROOM = 1.25;
const float PETAL_LENGTH = 0.017, DRIFT_ROOM = 0.06;

const vec3 PAD[PADS] = vec3[](
    vec3(-0.12, 0.13, 1.00), vec3(0.23, 0.05, 0.62), vec3(0.02, 0.44, 0.50), vec3(0.42, 0.13, 0.30), vec3(0.24, 0.31, 0.22),
    vec3(-0.06, -0.07, 0.95), vec3(-0.35, -0.02, 0.58), vec3(-0.12, -0.36, 0.42), vec3(-0.33, -0.23, 0.20));
const int PADS_IN_LOWER_LEFT = 5;

void main() {
    int number = gl_InstanceIndex;
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec4 a = random(number, 800);
    float day = TAU * iTime / LOOP_SECONDS;
    vec2 edge = vec2(iResolution.x / iResolution.y, 1.0), middle;
    float size, angle;
    bool pad = number < PADS;
    if (pad) {
        vec3 plan = PAD[number];
        middle = (number < PADS_IN_LOWER_LEFT ? -edge : edge) + plan.xy;
        middle += 0.010 * vec2(sin(41.0 * day + TAU * a.x), cos(29.0 * day + TAU * a.y));
        size = mix(SMALLEST_PAD, LARGEST_PAD, plan.z);
        angle = TAU * a.z + 0.09 * sin(23.0 * day + TAU * a.w);
        corner *= SHADOW_ROOM;
    } else {
        float trips = 2.0 + float(number % 3);
        float way = fract(a.x + trips * iTime / LOOP_SECONDS);
        middle = vec2(mix(-edge.x - DRIFT_ROOM, edge.x + DRIFT_ROOM, way), mix(-0.95, 0.95, a.y));
        middle += vec2(0.05, 0.09) * sin(vec2(17.0, 11.0) * day + TAU * a.zw);
        size = PETAL_LENGTH * mix(0.75, 1.2, a.z);
        angle = TAU * a.w + 9.0 * day * (a.z < 0.5 ? 1.0 : -1.0) + 0.5 * sin(37.0 * day + TAU * a.y);
    }
    place = corner;
    state = vec4(pad ? 1.0 : 0.0, size, float(number), angle);
    gl_Position = vec4(clip_from(middle + turned(corner, angle) * size), 0.0, 1.0);
}
