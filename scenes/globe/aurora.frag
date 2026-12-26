layout(location = 0) in vec3 place;
layout(location = 1) in vec2 across;
layout(location = 2) in float light;
layout(location = 3) flat in float diffuse;
layout(location = 0) out vec4 color;

const vec3 FOOT = vec3(0.24, 0.50, 0.36), CROWN = vec3(0.20, 0.20, 0.34);

void main() {
    vec2 seen = place.xy / (CAMERA_DISTANCE - place.z) / APPARENT_RADIUS;
    bool behind_earth = place.z < 1.0 / CAMERA_DISTANCE && dot(seen, seen) < 1.0;
    if (behind_earth) discard;
    float up = across.y, middle = 1.0 - pow(2.0 * across.y - 1.0, 2.0);
    vec3 curtain = smoothstep(0.0, 0.10, up) * (FOOT * exp(-5.0 * up) + CROWN * 0.5 * exp(-2.0 * up)) * (1.0 - up);
    color = vec4(light * mix(curtain, FOOT * 0.30 * middle * middle, diffuse) * (1.0 - iLight), 0.0);
}
