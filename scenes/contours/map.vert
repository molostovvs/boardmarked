// One instance is one row of cells. Heights are computed at the corners and are linear in between; a cell is about
// 12 pixels wide, so a line differs from the exact one by a fraction of a pixel.
layout(location = 0) out vec3 height;         // the height, and its change per pixel in x and y
layout(location = 1) out vec2 place;          // -1 to 1 on the screen

const float TAU = 6.2831853, LOOP = 2400.0;
const vec2 CELLS = vec2(288.0, 120.0);

void main() {
    vec2 cell = vec2(gl_VertexIndex >> 1, gl_InstanceIndex + (gl_VertexIndex & 1));
    place = cell / CELLS * 2.0 - 1.0;
    vec2 p = place * vec2(iResolution.x / iResolution.y, 1.0);
    float t = iTime / LOOP * TAU;

    // A sum of waves in many directions looks like hills. Each wave moves a whole number of lengths in a loop.
    float h = 0.0, total = 0.0;
    vec2 slope = vec2(0.0);
    for (int i = 0; i < 18; i++) {
        float n = float(i), angle = n * 2.3999632, k = 1.5 * pow(1.13, n), a = pow(k, -1.7);
        vec2 dir = vec2(cos(angle), sin(angle)) * k;
        float turns = float(1 + (i * 7) % 5) * (i % 2 == 0 ? 1.0 : -1.0), phase = dot(dir, p) + turns * t * 1.0 + n * n * 1.7;
        h += a * sin(phase);
        slope += a * cos(phase) * dir;
        total += a * a;
    }
    float scale = 1.0 / sqrt(total);
    height = vec3(h * scale, slope * scale * 2.0 / iResolution.y);
    gl_Position = vec4(place, 0.0, 1.0);
}
