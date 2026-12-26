layout(location = 0) out vec4 color;

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void main() {
    vec2 from_now = (gl_FragCoord.xy - now()) / iResolution.y;
    float near = 1.0 / (1.0 + 2.5 * dot(from_now, from_now));
    vec3 night = NIGHT * (0.55 + 0.75 * near), day = PAPER * (0.965 + 0.035 * near);
    color = vec4(mix(night, day, iLight) + 1.5 / 255.0 * grain(gl_FragCoord.xy), 1.0);
}
