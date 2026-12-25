#include "globe.glsl"
layout(location = 0) out float pixels_from_middle;
layout(location = 1) out float along;
layout(location = 2) out float visibility;
layout(location = 3) flat out float head;

const float PIECES_PER_ARC = 64.0, HALF_STRIP_PIXELS = 3.0;
const uint TRIPS_PER_LOOP = 50u, TRIES_TO_FIND_LAND = 6u;

vec3 city(uint seed) {
    vec3 p;
    for (uint i = 0u; i < TRIES_TO_FIND_LAND; i++) {
        vec3 r = random(seed * TRIES_TO_FIND_LAND + i);
        p = on_sphere(r.x * 1.7 - 0.85, r.y * TAU);
        if (height_above_sea(p) > 0.1) break;
    }
    return p;
}

vec3 arc(vec3 from, vec3 to, float s) {
    float angle = acos(clamp(dot(from, to), -0.999, 0.999));
    vec3 on_ground = (from * sin((1.0 - s) * angle) + to * sin(s * angle)) / sin(angle);
    float longer_is_higher = 0.55 * angle / TAU * 4.0 * s * (1.0 - s);
    return seen_by_camera(on_ground * (1.002 + longer_is_higher));
}

void main() {
    uint arc_number = uint(gl_InstanceIndex);
    float trips = float(TRIPS_PER_LOOP) * iTime / LOOP_SECONDS + random(arc_number + 9000u).x;
    uint trip = arc_number * TRIPS_PER_LOOP + uint(trips) % TRIPS_PER_LOOP;
    vec3 from = city(trip * 2u), to = normalize(mix(from, city(trip * 2u + 1u), 0.7));
    head = fract(trips) * 1.8 - 0.2;

    along = float(gl_VertexIndex >> 1) / PIECES_PER_ARC;
    vec3 seen = arc(from, to, along);
    vec2 pixel = to_pixel(seen), direction = normalize(to_pixel(arc(from, to, along + 0.01)) - pixel + 1e-4);
    visibility = mix(0.04, 1.0, on_the_visible_side(seen));

    pixels_from_middle = (gl_VertexIndex & 1) == 0 ? -HALF_STRIP_PIXELS : HALF_STRIP_PIXELS;
    pixel += vec2(-direction.y, direction.x) * pixels_from_middle;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
