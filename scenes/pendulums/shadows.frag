layout(location = 0) in vec2 across;
layout(location = 1) flat in float softness;
layout(location = 2) flat in vec2 moved;
layout(location = 0) out vec4 color;

const float HATCH_PIXELS = 7.0;

float shade_during_frame() {
    const int MOMENTS = 5;
    float shade = 0.0;
    for (int i = 0; i < MOMENTS; i++) {
        float from_center = length(across - moved * (float(i) / float(MOMENTS - 1) - 0.5));
        shade += 1.0 - smoothstep(1.0 - softness, 1.0 + softness, from_center);
    }
    return shade / float(MOMENTS);
}

void main() {
    float unit = iResolution.y / 1440.0, shade = shade_during_frame();
    float slant = (gl_FragCoord.x * 0.45 + gl_FragCoord.y) / (unit * 1.0966);
    float from_line = abs(fract(slant / HATCH_PIXELS) - 0.5) * HATCH_PIXELS;
    float line = 1.0 - smoothstep(0.35, 1.35, from_line);
    float inked = line * smoothstep(0.0, 0.35, shade) * mix(1.0, shade, min(length(moved), 1.0));
    color = mix(vec4(0.0, 0.0, 0.0, 0.85 * shade), vec4(param_color, 1.0) * 0.50 * inked, iLight);
}
