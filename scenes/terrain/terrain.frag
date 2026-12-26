layout(location = 0) in float line;
layout(location = 1) in float line_spacing_pixels;
layout(location = 2) in float line_light;
layout(location = 3) in float soft_light;
layout(location = 0) out vec4 color;

const vec3 PAPER = vec3(0.962, 0.960, 0.946);

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void main() {
    float pixels_to_line = abs(line - round(line)) * line_spacing_pixels, unit = iResolution.y / 1440.0;
    float sharp = clamp(0.5 + unit - pixels_to_line, 0.0, 1.0);
    float halo = max(1.0 - pixels_to_line * 0.05 / unit, 0.0);
    float light = (sharp + 0.10 * param_glow * halo * halo * halo) * smoothstep(1.0, 3.0, line_spacing_pixels) * line_light + soft_light;
    float noise = grain(gl_FragCoord.xy) * 4.0 / 255.0;
    vec3 picture = light / (0.75 + light) * param_color + noise + 0.012;
    if (iLight > 0.0) picture = mix(picture, PAPER * exp(-light * (1.0 - param_color)) + 0.5 * noise, iLight);
    color = vec4(picture, 1.0);
}
