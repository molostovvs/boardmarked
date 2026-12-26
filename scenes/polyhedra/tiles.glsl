#include "planes.glsl"

layout(location = 0) out vec2 place;
layout(location = 1) flat out int faces_here;
layout(location = 2) flat out vec4 planes_here[MOST_FACES_IN_A_TILE];

const int FACES = 2 * PAIRS_OF_FACES;
const float TILE = 2.0 * REACH / float(TILES_IN_A_ROW), TILE_RADIUS = 0.70710678 * TILE;
const float LIGHT_REACH = 0.012, FAINTEST = 0.006;
const vec4 CORNERS_X = vec4(-0.5, 0.5, -0.5, 0.5) * TILE, CORNERS_Y = vec4(-0.5, -0.5, 0.5, 0.5) * TILE;
const int SURELY_SEEN = 0, MAYBE_SEEN = 1, LIGHT_FROM_ASIDE = 5, RANKS = 13;

float most_light(float from_middle) { return exp(-max(abs(from_middle) - TILE_RADIUS, 0.0) / LIGHT_REACH); }

vec4 plane_of(Solid solid, Normals normals, int number) {
    vec3 normal = face_normal(normals, number >> 1);
    return plane_on_screen((number & 1) == 0 ? normal : -normal, face_distance(solid, number >> 1));
}

int rank_of_light(float light) { return light < FAINTEST ? RANKS : LIGHT_FROM_ASIDE + int(-log2(min(light, 1.0))); }

vec4 at_corners(Face f) { return f.nearness + f.slope.x * CORNERS_X + f.slope.y * CORNERS_Y; }

struct SeenAtCorners { ivec4 number; vec4 nearness; };

bool is_covered(Face f, mat4 seen) {
    bool covered = false;
    for (int i = 0; i < 4; i++) {
        vec4 behind = at_corners(f) - seen[i];
        covered = covered || (f.front ? all(greaterThan(behind, vec4(0.0))) : all(lessThan(behind, vec4(0.0))));
    }
    return covered;
}

bool choose_faces(mat3 view) {
    vec2 middle = (vec2(gl_InstanceIndex % TILES_IN_A_ROW, gl_InstanceIndex / TILES_IN_A_ROW) + 0.5) * TILE - REACH;
    place = middle + (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) - 0.5) * TILE;
    faces_here = 0;

    Solid solid = solid_now();
    Normals normals = normals_of(solid, view);
    int number_of_front = 0, number_of_back = 0, number_of_outline = 0;
    SeenAtCorners fronts, backs;
    fronts.number = backs.number = ivec4(0);
    fronts.nearness = vec4(1e9);
    backs.nearness = vec4(-1e9);
    Face front = Face(vec3(0.0), vec2(0.0), 1e9, true), back = Face(vec3(0.0), vec2(0.0), -1e9, false);
    for (int i = 0; i < FACES; i++) {
        Face f = face_of(plane_of(solid, normals, i), middle);
        if (f.front && f.nearness < front.nearness) {
            front = f;
            number_of_front = i;
        }
        if (!f.front && f.nearness > back.nearness) {
            back = f;
            number_of_back = i;
        }
        bvec4 is_front = lessThan(at_corners(f), f.front ? fronts.nearness : vec4(-1e9)), is_back = greaterThan(at_corners(f), f.front ? vec4(1e9) : backs.nearness);
        fronts.nearness = mix(fronts.nearness, at_corners(f), is_front);
        backs.nearness = mix(backs.nearness, at_corners(f), is_back);
        fronts.number = mix(fronts.number, ivec4(i), is_front);
        backs.number = mix(backs.number, ivec4(i), is_back);
    }
    uint surely_seen = 1u << number_of_front | 1u << number_of_back;
    mat4 seen_fronts, seen_backs;
    for (int i = 0; i < 4; i++) {
        surely_seen |= 1u << fronts.number[i] | 1u << backs.number[i];
        seen_fronts[i] = at_corners(face_of(plane_of(solid, normals, fronts.number[i]), middle));
        seen_backs[i] = at_corners(face_of(plane_of(solid, normals, backs.number[i]), middle));
    }
    float beyond = -1e9;
    for (int i = 0; i < FACES; i++) {
        float beyond_this = beyond_outline(face_of(plane_of(solid, normals, i), middle), front, back);
        if (beyond_this > beyond) {
            beyond = beyond_this;
            number_of_outline = i;
        }
    }
    surely_seen |= 1u << number_of_outline;
    float outline_light = most_light(beyond);
    if (beyond > 0.0 && outline_light < FAINTEST) return false;

    vec3 halfway = halfway_to_lamp(point_at(middle, front.nearness));
    uint ranked[RANKS + 1];
    for (int rank = 0; rank <= RANKS; rank++) ranked[rank] = 0u;
    for (int i = 0; i < FACES; i++) {
        Face f = face_of(plane_of(solid, normals, i), middle), seen = f.front ? front : back;
        float light = light_on_edge(f, seen, halfway), short_of_outline = (beyond - beyond_outline(f, front, back)) / TILE_RADIUS;
        int rank = rank_of_light(max(light * most_light(distance_between(f, seen)), outline_light * (1.0 - 0.5 * short_of_outline)));
        if (!is_covered(f, f.front ? seen_fronts : seen_backs)) rank = min(rank, MAYBE_SEEN + int(3.99 * (1.0 - light)));
        if ((surely_seen >> i & 1u) != 0u) rank = SURELY_SEEN;
        ranked[rank] |= 1u << i;
    }
    int rank = 0;
    for (int slot = 0; slot < MOST_FACES_IN_A_TILE; slot++) {
        while (rank < RANKS && ranked[rank] == 0u) rank++;
        if (rank == RANKS) break;
        planes_here[slot] = plane_of(solid, normals, findLSB(ranked[rank]));
        ranked[rank] &= ranked[rank] - 1u;
        faces_here = slot + 1;
    }
    return true;
}
