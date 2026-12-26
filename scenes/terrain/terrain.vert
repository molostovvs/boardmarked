#include "terrain.glsl"
layout(location = 0) out float line;
layout(location = 1) out float line_spacing_pixels;
layout(location = 2) out float line_light;
layout(location = 3) out float soft_light;

const float COLUMNS = 430.0;

void main() {
    Point p = point_of_terrain(float(gl_InstanceIndex + 1 - (gl_VertexIndex & 1)) / COLUMNS, ROWS - float(gl_VertexIndex >> 1));
    vec2 from_center = (p.screen - vec2(0.5, 0.55)) * vec2(1.3, 1.6);
    float vignette = clamp(1.0 - 0.55 * dot(from_center, from_center), 0.25, 1.0), sharpness = smoothstep(0.15, 0.6, p.clearness);
    vignette = mix(vignette, 1.0, iLight);
    line = p.line;
    line_spacing_pixels = p.line_spacing * iResolution.y;
    line_light = p.line_light * vignette * sharpness;
    float blurred_lines = p.line_light * (1.0 - sharpness) * LINE_WIDTH / max(p.line_spacing, LINE_WIDTH);
    soft_light = (blurred_lines + p.ground_light + mix(1.0, 0.35, iLight) * param_glow * textureLod(iChannel0, p.screen, 0.0).r) * vignette;
    gl_Position = vec4(p.screen * 2.0 - 1.0, 0.0, 1.0);
}
