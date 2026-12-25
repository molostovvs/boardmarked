// One instance is one closed curve: two pendulums swing across, two up and down. The next curve starts a bit later.
layout(location = 0) out float across;        // from the middle of the line, in pixels
layout(location = 1) out float light;

const float TAU = 6.2831853, LOOP = 1800.0;
const float PIECES = 600.0;                   // vertices / 2 - 1 in scene.toml
const float REACH = 1.7;                      // half width of the drawn strip in pixels, with its soft edges

vec2 curve(float s) {
    float t = iTime / LOOP * TAU, shift = float(gl_InstanceIndex) / float(param_lines - 1);
    float a = 1.1 * shift, b = 0.7 * shift;
    vec2 p = vec2(sin(2.0 * s + 3.0 * t + a) + 0.45 * sin(3.0 * s - 5.0 * t + 2.0 * b),
                  sin(3.0 * s - 2.0 * t + b) * 0.62 + 0.28 * sin(1.0 * s + 4.0 * t - 2.0 * a));
    p *= 0.75 + 0.25 * shift;
    return 0.5 * iResolution.xy + p * vec2(0.85, 0.5) * iResolution.y;
}

void main() {
    float s = float(gl_VertexIndex >> 1) / PIECES * TAU, shift = float(gl_InstanceIndex) / float(param_lines - 1);
    vec2 pixel = curve(s), along = normalize(curve(s + 0.002) - pixel);
    light = 0.23 * (0.25 + 0.75 * shift * shift) * (0.6 + 0.4 * sin(s + 6.0 * iTime / LOOP * TAU));
    across = (gl_VertexIndex & 1) == 0 ? -REACH : REACH;
    pixel += vec2(-along.y, along.x) * across;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
