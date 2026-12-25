const float TAU = 6.2831853, LOOP_SECONDS = 600.0;
const float PLANET_TURNS_PER_LOOP = 2.0, AXIS_TILT = 0.41;
const float CAMERA_DISTANCE = 4.0, ZOOM = 3.3;

mat2 rotation(float angle) {
    return mat2(cos(angle), -sin(angle), sin(angle), cos(angle));
}

vec3 seen_by_camera(vec3 p) {
    p.xz = rotation(PLANET_TURNS_PER_LOOP * iTime / LOOP_SECONDS * TAU) * p.xz;
    p.yz = rotation(-AXIS_TILT) * p.yz;
    p.xy = rotation(-0.2838) * p.xy;
    return p;
}

vec3 to_camera(vec3 seen) {
    return normalize(vec3(0.0, 0.0, CAMERA_DISTANCE) - seen);
}

float on_the_visible_side(vec3 seen) {
    return smoothstep(-0.05, 0.25, dot(seen, to_camera(seen)));
}

vec2 to_pixel(vec3 seen) {
    return vec2(0.6, 0.5) * iResolution.xy + seen.xy / (CAMERA_DISTANCE - seen.z) * ZOOM * 0.5 * iResolution.y;
}

vec3 on_sphere(float height, float longitude) {
    return vec3(sqrt(1.0 - height * height) * vec2(cos(longitude), sin(longitude)), height).xzy;
}

vec3 random(uint seed) {
    uvec3 v = uvec3(seed, seed * 3u + 11u, seed * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzx * v.zxy;
        v ^= v >> 16u;
    }
    return vec3(v) / 4294967296.0;
}

float height_above_sea(vec3 p) {
    p += 0.45 * sin(p.yzx * 3.1 + vec3(0.4, 2.0, 4.1));
    float continents = sin(dot(p, vec3(2.1, 1.3, -1.7)) + 0.6) + sin(dot(p, vec3(-1.9, 2.4, 1.2)) + 2.2) + 0.6 * sin(dot(p, vec3(3.7, -2.9, 4.3)));
    float bays = 0.35 * sin(dot(p, vec3(-9.0, 7.0, 6.0))) + 0.2 * sin(dot(p, vec3(13.0, 11.0, -17.0)));
    return continents + bays + 0.05;
}
