layout(location = 0) in vec2 from_sun;
layout(location = 1) in vec3 direction;
layout(location = 2) flat in float sun_radius;
layout(location = 0) out vec4 color;

float finer(vec3 p) { return 0.6 * rough(p) + 0.4 * rough(p * 6.3 + 11.0); }

void main() {
    vec3 d = normalize(direction);
    float bend = 0.05 * (rough(d * 2.0 + 31.0) - 0.5), across = dot(d, GALACTIC_POLE) + bend;
    float toward_center = dot(d, GALACTIC_CENTER);
    float thickness = mix(0.085, 0.20, smoothstep(0.3, 1.0, toward_center));
    float starlight = exp(-abs(across) / thickness - across * across / 0.05);
    float clouds = finer(d * 6.0 + 2.0), dust = finer(d * 8.0 + 1.1 * clouds + 20.0);
    float lane = exp(-pow((across + 0.09 * (clouds - 0.5)) / (0.45 * thickness + 0.012), 2.0));
    starlight *= (0.55 + 0.75 * smoothstep(-0.3, 1.0, toward_center)) * smoothstep(0.28, 0.72, clouds);
    starlight *= 1.0 - 0.92 * lane * smoothstep(0.40, 0.58, dust);
    color = vec4(vec3(starlight), 1.0);
}
