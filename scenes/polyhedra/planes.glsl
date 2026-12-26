#include "solid.glsl"

struct Face { vec3 normal; vec2 slope; float nearness; bool front; };

vec4 plane_on_screen(vec3 normal, float from_center) {
    float camera_inside = from_center - CAMERA_DISTANCE * normal.z;
    return vec4(vec3(normal.xy, -normal.z * ZOOM) / camera_inside, camera_inside);
}

Face face_of(vec4 plane, vec2 place) {
    return Face(vec3(plane.xy, -plane.z / ZOOM) * plane.w, plane.xy, dot(plane.xyz, vec3(place, 1.0)), plane.w < 0.0);
}

float distance_between(Face a, Face b) { return (a.nearness - b.nearness) / max(length(a.slope - b.slope), 1e-6); }

float beyond_outline(Face f, Face front, Face back) { return f.front ? distance_between(back, f) : distance_between(f, front); }

float crease(Face a, Face b) { return smoothstep(0.0, 0.16, 1.0 - dot(a.normal, b.normal)); }

vec3 point_at(vec2 place, float nearness) { return vec3(0.0, 0.0, CAMERA_DISTANCE) + vec3(place, -ZOOM) / max(nearness, 0.1); }

vec3 halfway_to_lamp(vec3 at) { return normalize(normalize(LAMP - at) + vec3(0.0, 0.0, 1.0)); }

float glint(Face a, Face b, vec3 halfway) {
    vec3 outward = normalize(a.normal + b.normal + vec3(0.0, 0.0, 1e-4));
    return pow(max(dot(outward, halfway), 0.0), 10.0);
}

float light_on_edge(Face f, Face seen, vec3 halfway) { return crease(f, seen) * (0.54 + 0.46 * glint(f, seen, halfway)); }
