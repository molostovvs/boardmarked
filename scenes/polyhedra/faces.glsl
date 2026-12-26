#include "planes.glsl"

layout(location = 0) in vec2 place;
layout(location = 1) flat in int faces_here;
layout(location = 2) flat in vec4 planes_here[MOST_FACES_IN_A_TILE];

Face face_at(int number) { return face_of(planes_here[number], place); }

void find_faces(out Face front, out Face back) {
    front = Face(vec3(0.0), vec2(0.0), 1e9, true);
    back = Face(vec3(0.0), vec2(0.0), -1e9, false);
    for (int i = 0; i < MOST_FACES_IN_A_TILE; i++) {
        if (i >= faces_here) break;
        Face f = face_at(i);
        if (f.front && f.nearness < front.nearness) front = f;
        if (!f.front && f.nearness > back.nearness) back = f;
    }
}
