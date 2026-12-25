layout(location = 0) in vec2 across;
layout(location = 1) flat in float len;
layout(location = 2) in vec2 look;
layout(location = 0) out vec4 color;

void main() {
    float unit = iResolution.y / 1440.0;
    float d = length(vec2(across.x, max(max(-across.y, across.y - len), 0.0)));
    // Fades from the middle to the edges: that smooths a thin line and looks out of focus on a wide one.
    float soft = max(2.0 * look.y, 1.0), line = clamp(1.0 - d / soft, 0.0, 1.0);
    line = line * line * (3.0 - 2.0 * line);
    // Up to five lines meet in a corner and add up there.
    line *= mix(0.3, 1.0, clamp(min(across.y, len - across.y) / (3.0 * soft), 0.0, 1.0));
    float halo = max(1.0 - d / (look.y + 17.0 * unit), 0.0);
    float light = look.x * (line + param_glow * 0.16 * halo * halo * halo);
    // grain hides the steps of 8-bit colors in the dark halo
    vec3 p = fract(gl_FragCoord.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    light += (fract((p.x + p.y) * p.z) - 0.5) / 255.0 * step(0.001, halo);
    color = vec4(light * param_color, 1.0);
}
