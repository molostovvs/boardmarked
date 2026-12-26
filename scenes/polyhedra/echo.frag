#include "faces.glsl"

layout(location = 0) out vec4 color;

const float EDGE_BLUR = 0.017, OUTLINE_BLUR = 0.045;

float soft_line(float d) { return exp(-d * d / (EDGE_BLUR * EDGE_BLUR)); }

float light_through(vec3 normal) { return 0.35 + 0.65 * pow(abs(normal.x * 0.8 + normal.y * 0.6), 1.5); }

void main() {
    if (dot(place, place) > REACH * REACH) discard;
    Face front, back;
    find_faces(front, back);
    if (front.nearness < back.nearness) discard;
    float edges = 0.0, beyond = -1.0;
    for (int i = 0; i < FACES; i++) {
        Face f = face_at(i), seen = f.front ? front : back;
        edges = max(edges, soft_line(distance_to_edge(f, seen)) * crease(f, seen) * (f.front ? 1.0 : 0.25));
        beyond = max(beyond, beyond_outline(f, front, back));
    }
    float faces = 0.6 * light_through(front.normal) + 0.4 * light_through(back.normal);
    color = vec4(vec2(faces, edges) * smoothstep(0.0, OUTLINE_BLUR, -beyond), 0.0, 1.0);
}
