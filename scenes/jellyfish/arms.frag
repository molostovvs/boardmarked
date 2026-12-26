layout(location = 0) in vec3 normal;
layout(location = 1) in vec3 place;
layout(location = 2) flat in float clearness;
layout(location = 0) out vec4 density;

void main() {
    float along = place.x, across = place.y, facing = normalize(normal).z, squared = facing * facing;
    float to_edge = 1.0 - across;
    float cover = smoothstep(0.0, max(0.22, 1.5 * fwidth(across)), to_edge) * smoothstep(0.0, max(0.10, 1.5 * fwidth(across)), across);
    cover *= smoothstep(0.0, 2.5, squared / max(fwidth(squared), 1e-6));
    float creases = value_noise(vec2(place.z * 55.0, across * 2.5)) * 0.6 + value_noise(vec2(place.z * 130.0, across * 4.0 + 7.0)) * 0.4;
    float fold = 1.0 - abs(facing);
    float film = (0.030 + 0.20 * fold * fold) * (0.25 + 1.5 * creases) + 0.10 * exp(-to_edge / 0.25) + 0.11 * exp(-pow((across - 0.16) / 0.10, 2.0));
    float fade = smoothstep(0.0, 0.08, along) * (1.0 - smoothstep(0.30, 1.0, along));
    vec2 tissue = film * mix(vec2(1.0, 0.75), vec2(0.6, 1.7), iLight);
    density = vec4(tissue, 0.0, 0.0) * cover * fade * clearness;
}
