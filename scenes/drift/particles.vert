// One instance is one particle. Its place follows from its number and the time, so nothing is stored.
layout(location = 0) out vec2 corner;         // -1 to 1
layout(location = 1) flat out vec3 light;

const float TAU = 6.2831853, LOOP = 1200.0;

// PCG: four independent numbers from 0 to 1.
vec4 random(uint n) {
    uvec4 v = uvec4(n, n + 71u, n * 3u + 11u, n * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzxy * v.wxyz;
        v ^= v >> 16u;
    }
    return vec4(v) / 4294967296.0;
}

void main() {
    vec4 r = random(uint(gl_InstanceIndex));
    float t = iTime / LOOP * TAU, aspect = iResolution.x / iResolution.y;

    // Whole numbers of trips from left to right in a loop.
    float trips = 5.0 + floor(r.w * 5.0), s = fract(r.x + trips * iTime / LOOP);
    float x = (s * 2.0 - 1.0) * 1.12 * aspect;

    // A band that is folded twice across: particles gather where it turns, and those edges become threads.
    int band = gl_InstanceIndex % 3;
    float b = float(band), k = x + b * 1.7;
    float center = 0.34 * sin(k * 0.75 + t * 2.0 + b) + 0.16 * sin(k * 1.55 - t * 3.0 + 2.0 * b) + (b - 1.0) * 0.28;
    float width = 0.30 + 0.16 * sin(k * 0.9 - t * 2.0 + 1.3 * b);
    float across = r.y * TAU * 0.5 * (1.0 + 0.5 * sin(k * 0.6 + t * 3.0)) + 1.4 * sin(k * 0.8 - t * 2.0) + b;
    float y = center + width * cos(across) + 0.10 * width * cos(3.0 * across + k * 2.0 + t * 3.0);
    float z = sin(across) * width * 2.2 + 0.25 * sin(k * 1.3 + t * 2.0);       // positive: towards the viewer
    float loose = (r.z - 0.5);
    y += 0.05 * loose * loose * loose * 8.0;

    float unit = iResolution.y / 1440.0, blur = abs(z - 0.1) * 3.2;
    float radius = 0.85 + 0.5 * r.w + blur;                     // of the bright part, in pixels
    float strength = (0.25 + 0.75 * r.z * r.z) * exp(1.1 * z) * 1.5;
    light = param_color * strength / (radius * radius);
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 pixel = (vec2(x, y) * 0.5 * iResolution.y + 0.5 * iResolution.xy) + corner * 2.6 * radius * unit;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
