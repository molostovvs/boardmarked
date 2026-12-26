layout(location = 0) out float across;
layout(location = 1) flat out vec4 layer_mask;
layout(location = 2) out float half_width_pixels;

const int POINTS = 12;

void main() {
    int branch = gl_InstanceIndex / (TWIGS + 1), twig = gl_InstanceIndex % (TWIGS + 1) - 1, layer = layer_of(branch);
    Curve c = branch_curve(branch, layer);
    float thick = 0.0085, thin = 0.0035;
    if (twig >= 0) {
        c = twig_curve(c, branch, twig);
        thick = 0.0036;
        thin = 0.0016;
    }
    float s = float(gl_VertexIndex >> 1) / float(POINTS - 1);
    float half_width = mix(thick, thin, s);
    float drawn = half_width + 2.0 / iResolution.y;
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float angle = c.angle + c.bend * s;
    across = side * drawn * 0.5 * iResolution.y;
    half_width_pixels = half_width * 0.5 * iResolution.y;
    layer_mask = only_in(layer);
    gl_Position = on_screen(along(c, s) + side * drawn * vec2(-sin(angle), cos(angle)));
}
