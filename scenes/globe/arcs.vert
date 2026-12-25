#include "globe.glsl"
// One instance is one arc between two cities. When its light has arrived, it starts again between two others.
layout(location = 0) out float across;        // from the middle of the line, in pixels
layout(location = 1) out float along;         // 0 to 1
layout(location = 2) out float light;
layout(location = 3) flat out float head;     // where the light is, in the units of `along`

const float PIECES = 64.0;                    // vertices / 2 - 1 in scene.toml
const float TRIPS = 50.0;                     // of an arc in a loop
const float REACH = 3.0;                      // half width of the drawn strip in pixels

// A city on land. Some tries in a row find the sea; then the last one has to do.
vec3 city(uint n) {
    vec3 p;
    for (uint i = 0u; i < 6u; i++) {
        vec3 r = random(n * 6u + i);
        float y = r.x * 1.7 - 0.85;
        p = vec3(sqrt(1.0 - y * y) * vec2(cos(r.y * TAU), sin(r.y * TAU)), y).xzy;
        if (land(p) > 0.1) break;
    }
    return p;
}

vec3 arc(vec3 a, vec3 b, float s) {
    float angle = acos(clamp(dot(a, b), -0.999, 0.999));
    vec3 p = (a * sin((1.0 - s) * angle) + b * sin(s * angle)) / sin(angle);
    return view(p * (1.002 + 0.55 * angle / TAU * 4.0 * s * (1.0 - s)));
}

void main() {
    uint arc_number = uint(gl_InstanceIndex);
    float trip = TRIPS * iTime / LOOP + random(arc_number + 9000u).x;
    uint n = arc_number * uint(TRIPS) + uint(trip) % uint(TRIPS);
    vec3 a = city(n * 2u), b = normalize(mix(a, city(n * 2u + 1u), 0.7));
    head = fract(trip) * 1.8 - 0.2;

    along = float(gl_VertexIndex >> 1) / PIECES;
    vec3 p = arc(a, b, along);
    vec2 pixel = to_pixel(p), next = to_pixel(arc(a, b, along + 0.01)), way = normalize(next - pixel + 1e-4);
    light = mix(0.04, 1.0, in_front(p));

    across = (gl_VertexIndex & 1) == 0 ? -REACH : REACH;
    pixel += vec2(-way.y, way.x) * across;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
