layout(location = 0) in vec2 pixels;
layout(location = 1) flat in vec3 strength;
layout(location = 0) out vec4 color;

const vec3 WARM = vec3(1.0, 0.86, 0.67), COOL = vec3(0.86, 0.93, 1.0), INK = vec3(0.62, 0.36, 0.22);

void main() {
    float d = length(pixels), brightness = strength.x * strength.y;
    float core = exp(-d * d / (1.7 + 4.0 * strength.x)), halo = exp(-d / 6.0) * 0.26 * strength.x * smoothstep(26.0, 12.0, d);
    vec3 night = mix(WARM, COOL, strength.z * strength.z) * brightness * (core * 1.25 + halo);
    color = mix(vec4(night, 0.0), vec4(INK, 1.0) * core * strength.y * (0.45 + 0.55 * strength.x), iLight);
}
