layout(location = 0) in vec2 pixels_across_along;
layout(location = 1) flat in float length_pixels;
layout(location = 2) in float brightness;
layout(location = 3) in float half_width_pixels;
layout(location = 0) out vec4 color;

const float HALO_PIXELS = 16.0;

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void main() {
    float unit = iResolution.y / 1440.0, along = pixels_across_along.y;
    float to_nearest_end = min(along, length_pixels - along);
    float distance_to_line = length(vec2(pixels_across_along.x, max(-to_nearest_end, 0.0)));

    float fade_pixels = max(2.0 * half_width_pixels, 1.0);
    float line = smoothstep(0.0, 1.0, 1.0 - distance_to_line / fade_pixels);
    float share_where_five_lines_meet = mix(0.3, 1.0, clamp(to_nearest_end / (3.0 * fade_pixels), 0.0, 1.0));
    float halo = max(1.0 - distance_to_line / (half_width_pixels + (1.0 + HALO_PIXELS) * unit), 0.0);

    float light = brightness * (line * share_where_five_lines_meet + param_glow * 0.16 * halo * halo * halo);
    light += grain(gl_FragCoord.xy) / 255.0 * step(0.001, halo);
    color = vec4(light * param_color, 1.0);
}
