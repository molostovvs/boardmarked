#include "solid.glsl"

layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 pairs_of_faces[PAIRS_OF_FACES];

const int FACES = 2 * PAIRS_OF_FACES;

struct Face { vec3 normal; vec2 slope; float nearness; bool front; };

Face face_at(int number) {
    vec4 pair = pairs_of_faces[number >> 1];
    vec3 normal = (number & 1) == 0 ? pair.xyz : -pair.xyz;
    float camera_inside = pair.w - CAMERA_DISTANCE * normal.z;
    return Face(normal, normal.xy / camera_inside, (dot(normal.xy, place) - normal.z * ZOOM) / camera_inside, camera_inside < 0.0);
}

float distance_to_edge(Face a, Face b) { return abs(a.nearness - b.nearness) / max(length(a.slope - b.slope), 1e-6); }

float beyond_outline(Face f, Face front, Face back) {
    Face near = f.front ? f : front, far = f.front ? back : f;
    return (far.nearness - near.nearness) / max(length(far.slope - near.slope), 1e-6);
}

float crease(Face a, Face b) { return smoothstep(0.0, 0.16, 1.0 - dot(a.normal, b.normal)); }

void find_faces(out Face front, out Face back) {
    front = Face(vec3(0.0), vec2(0.0), 1e9, true);
    back = Face(vec3(0.0), vec2(0.0), -1e9, false);
    for (int i = 0; i < FACES; i++) {
        Face f = face_at(i);
        if (f.front && f.nearness < front.nearness) front = f;
        if (!f.front && f.nearness > back.nearness) back = f;
    }
}
