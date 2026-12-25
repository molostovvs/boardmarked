// What both passes need: where the planet stands and how it turns. Its radius is 1.
const float TAU = 6.2831853, LOOP = 600.0;
const float DISTANCE = 4.0, ZOOM = 3.3;

vec3 view(vec3 p) {
    float a = 2.0 * iTime / LOOP * TAU, tilt = 0.41;
    p.xz = mat2(cos(a), -sin(a), sin(a), cos(a)) * p.xz;
    p.yz = mat2(cos(tilt), sin(tilt), -sin(tilt), cos(tilt)) * p.yz;
    p.xy = mat2(0.96, 0.28, -0.28, 0.96) * p.xy;
    return p;
}

vec2 to_pixel(vec3 p) {
    return vec2(0.6, 0.5) * iResolution.xy + p.xy / (DISTANCE - p.z) * ZOOM * 0.5 * iResolution.y;
}

// From 0 behind the planet to 1 on the side of the viewer.
float in_front(vec3 p) {
    vec3 to_viewer = normalize(vec3(0.0, 0.0, DISTANCE) - p);
    return smoothstep(-0.05, 0.25, dot(p, to_viewer));
}

// PCG: three independent numbers from 0 to 1.
vec3 random(uint n) {
    uvec3 v = uvec3(n, n * 3u + 11u, n * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzx * v.zxy;
        v ^= v >> 16u;
    }
    return vec3(v) / 4294967296.0;
}

// Above 0 on land. A few sine waves in different directions are enough for continents.
float land(vec3 p) {
    p += 0.45 * sin(p.yzx * 3.1 + vec3(0.4, 2.0, 4.1));
    float h = sin(dot(p, vec3(2.1, 1.3, -1.7)) + 0.6) + sin(dot(p, vec3(-1.9, 2.4, 1.2)) + 2.2) + 0.6 * sin(dot(p, vec3(3.7, -2.9, 4.3)));
    return h + 0.35 * sin(dot(p, vec3(-9.0, 7.0, 6.0))) + 0.2 * sin(dot(p, vec3(13.0, 11.0, -17.0))) + 0.05;
}
