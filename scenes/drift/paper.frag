layout(location = 0) out vec4 color;

const vec3 PAPER = vec3(0.962, 0.960, 0.950);

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void main() {
    vec2 from_center = gl_FragCoord.xy / iResolution.xy - 0.5;
    float paper = 1.0 - 0.07 * dot(from_center, from_center) + 2.0 / 255.0 * grain(gl_FragCoord.xy);
    color = vec4(PAPER * paper * iLight, 1.0);
}
