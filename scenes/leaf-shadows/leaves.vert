layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 layer_mask;
layout(location = 2) flat out vec3 shape;

const float STALK = 0.28, WIDEST = 0.40;

void main() {
    int leaf = gl_InstanceIndex % LEAVES, twig = gl_InstanceIndex / LEAVES % TWIGS;
    int branch = gl_InstanceIndex / (LEAVES * TWIGS), layer = layer_of(branch);
    ivec2 seed = ivec2(gl_InstanceIndex, 300);
    if (hash(seed) > param_leaves) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    Curve c = twig_curve(branch_curve(branch, layer), branch, twig);
    bool at_the_tip = leaf == LEAVES - 1;
    float s = at_the_tip ? 1.0 : (float(leaf) + 0.6 + 0.5 * hash(seed + 1)) / float(LEAVES);
    vec2 foot = along(c, s);
    float side = (leaf & 1) == 0 ? 1.0 : -1.0;
    float wind = gust(foot.x);
    float rate = between(0.45, 0.95, seed + 2);
    float flutter = swing(rate, hash(seed + 3)) + 0.5 * swing(1.7 * rate, hash(seed + 4));
    float angle = c.angle + c.bend * s + (at_the_tip ? 0.0 : side * between(0.55, 1.15, seed + 5));
    angle += turn_towards_ground(angle) * between(0.2, 0.7, seed + 6) + (0.035 + 0.09 * wind) * flutter;
    float turned = between(-1.15, 1.15, seed + 7) + (0.10 + 0.24 * wind) * (swing(0.8 * rate, hash(seed + 8)) + 0.4 * flutter);
    float size = between(0.085, 0.140, seed + 9) * (at_the_tip ? 0.85 : 1.0) * (1.05 - 0.25 * s);
    float width = size * max(abs(cos(turned)), 0.16);
    place = vec2(float(gl_VertexIndex & 1) * 2.0 - 1.0, mix(-STALK, 1.0, float(gl_VertexIndex >> 1)));
    place.x *= WIDEST + 0.10;
    shape = vec3(width, size, between(-0.10, 0.10, seed + 10)) * vec3(vec2(0.5 * iResolution.y), 1.0);
    layer_mask = only_in(layer);
    vec2 up = direction(angle);
    gl_Position = on_screen(foot + up * (place.y + STALK) * size + vec2(-up.y, up.x) * place.x * width);
}
