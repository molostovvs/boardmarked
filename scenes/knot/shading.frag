layout(location = 0) in float ink;
layout(location = 0) out vec4 color;

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void main() {
    float graphite = ink * (1.0 + 0.45 * grain(gl_FragCoord.xy));
    color = vec4(param_color, 1.0) * graphite;
}
