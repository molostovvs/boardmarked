layout(location = 0) out vec2 corner;
layout(location = 1) flat out float light;

const float SECONDS_BETWEEN = 40.0, FLASH_SECONDS = 0.7, HALF_SIZE = 10.0;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    uint key = uint(gl_InstanceIndex);
    Branch b = branch(CURVED_BRANCHES + int(random(key * 3u + 1u) * float(BARBS)), iChannel0);
    if (b.kind != BARB || grown_cells(b) < b.length_cells) return;
    vec2 p = on_window(b, in_panel(b, b.length_cells * random(key * 3u + 2u)));
    float turn = fract(iTime / SECONDS_BETWEEN + dot(p, vec2(0.35, 0.22)) + 0.30 * random(key * 3u)) - 0.5;
    float flash = max(FLASH_SECONDS, iTimeDelta), late = turn * SECONDS_BETWEEN / flash;
    light = param_sparks * remaining(b, b.base) * (1.0 - fresh_tip(b)) * (0.35 + 0.9 * b.random * b.random) * exp(-late * late) * FLASH_SECONDS / flash;
    if (light < 0.01) return;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    p += corner * HALF_SIZE / 720.0;
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
