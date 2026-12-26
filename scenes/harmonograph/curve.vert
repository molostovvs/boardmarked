layout(location = 0) out float pixels_from_middle;
layout(location = 1) out float light;
layout(location = 2) out float ink;

const float TAU = 6.2831853, LOOP_SECONDS = 900.0;
const float PIECES_PER_CURVE = 600.0, HALF_STRIP_PIXELS = 1.7, LINES_OF_FULL_INK = 100.0;

float whole_turns(float count) {
    return count * iTime / LOOP_SECONDS * TAU;
}

vec2 pendulums(float s, float delay) {
    float a = 1.1 * delay, b = 0.7 * delay;
    float across = sin(2.0 * s + whole_turns(3.0) + a) + 0.45 * sin(3.0 * s - whole_turns(5.0) + 2.0 * b);
    float up = 0.62 * sin(3.0 * s - whole_turns(2.0) + b) + 0.28 * sin(s + whole_turns(4.0) - 2.0 * a);
    return vec2(across, up);
}

vec2 curve_pixel(float s, float delay) {
    float size = 0.75 + 0.25 * delay;
    return 0.5 * iResolution.xy + pendulums(s, delay) * size * vec2(0.85, 0.5) * iResolution.y;
}

void main() {
    float s = float(gl_VertexIndex >> 1) / PIECES_PER_CURVE * TAU;
    float delay = float(gl_InstanceIndex) / float(param_lines - 1);
    vec2 pixel = curve_pixel(s, delay), along = normalize(curve_pixel(s + 0.002, delay) - pixel);
    light = 0.23 * (0.25 + 0.75 * delay * delay) * (0.6 + 0.4 * sin(s + whole_turns(6.0)));
    float paler_when_many = min(LINES_OF_FULL_INK / float(param_lines), 2.0);
    ink = iLight * paler_when_many * (0.12 + 0.12 * delay) * (0.75 + 0.25 * sin(s + whole_turns(6.0)));
    light = mix(light, ink, iLight);
    pixels_from_middle = (gl_VertexIndex & 1) == 0 ? -HALF_STRIP_PIXELS : HALF_STRIP_PIXELS;
    pixel += vec2(-along.y, along.x) * pixels_from_middle;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
