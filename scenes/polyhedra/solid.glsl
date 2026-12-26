const float CIRCUMRADIUS = 1.7320508, CAMERA_DISTANCE = 6.5, SIZE_ON_SCREEN = 0.72, REACH = SIZE_ON_SCREEN * 1.12;
const float ZOOM = SIZE_ON_SCREEN * 3.6172;
const int PAIRS_OF_FACES = 16, TILES_IN_A_ROW = 32, MOST_FACES_IN_A_TILE = 22;
const float GOLDEN = 0.6180340, INRADIUS = 1.3763819, OCTAHEDRON_EDGES = 1.2247449;
const vec2 HALFWAY_TO_ICOSAHEDRON = vec2(1.4733704, 1.6180340), HALFWAY_TO_CUBE = vec2(1.2247449, 1.4142136);
const float CLEARANCE = 0.5, AWAY = CIRCUMRADIUS + CLEARANCE;
const float SECONDS_PER_TOUR = 60.0, SECONDS_PER_TURN = 40.0;
const float REST = 0.14;
const int CHANGES = 4;

struct Solid { float cube_split; float twist; float cube_faces; float corner_faces; float edge_faces; };

float ease(float x) { return x * x * x * (x * (x * 6.0 - 15.0) + 10.0); }

Solid cube_to_dodecahedron(float x, float leaving) {
    float s = GOLDEN * x;
    return Solid(s, GOLDEN, (1.0 + s) / sqrt(1.0 + s * s), CIRCUMRADIUS + leaving, AWAY);
}

Solid icosahedron_to_octahedron(float x, float leaving) {
    float twist = GOLDEN * (1.0 - x), k = CIRCUMRADIUS / sqrt(1.0 + twist * twist);
    return Solid(GOLDEN, twist, CIRCUMRADIUS + leaving, (1.0 + twist) * k / CIRCUMRADIUS, k / length(vec2(1.0 - twist, 1.0)));
}

Solid dodecahedron_to_icosahedron(vec2 cube_and_corner_faces) {
    return Solid(GOLDEN, GOLDEN, cube_and_corner_faces.x, cube_and_corner_faces.y, cube_and_corner_faces.y);
}

Solid octahedron_to_cube(vec2 cube_and_corner_faces, float leaving) {
    return Solid(0.0, 0.0, cube_and_corner_faces.x, cube_and_corner_faces.y, OCTAHEDRON_EDGES + leaving);
}

vec2 cut(vec2 from, vec2 halfway, vec2 to, float x) { return x < 0.5 ? mix(from, halfway, 2.0 * x) : mix(halfway, to, 2.0 * x - 1.0); }

Solid solid_now() {
    float tour = fract(iTime / SECONDS_PER_TOUR) * float(CHANGES);
    int change = int(tour);
    float rest = min(fract(tour) / REST, 1.0), x = ease(max(fract(tour) - REST, 0.0) / (1.0 - REST));
    float leaving = CLEARANCE * ease(rest), coming = CLEARANCE - leaving;
    if (change == 0) return cube_to_dodecahedron(x, leaving);
    if (change == 1)
        return dodecahedron_to_icosahedron(cut(vec2(INRADIUS, CIRCUMRADIUS + coming), HALFWAY_TO_ICOSAHEDRON, vec2(CIRCUMRADIUS, INRADIUS), x));
    if (change == 2) return icosahedron_to_octahedron(x, leaving);
    return octahedron_to_cube(cut(vec2(CIRCUMRADIUS + coming, 1.0), HALFWAY_TO_CUBE, vec2(1.0, CIRCUMRADIUS), x), leaving);
}

mat3 turn(vec3 axis, float angle) {
    float c = cos(angle), s = sin(angle);
    return mat3(c) + (1.0 - c) * outerProduct(axis, axis) + s * mat3(0.0, axis.z, -axis.y, -axis.z, 0.0, axis.x, axis.y, -axis.x, 0.0);
}

mat3 object_to_camera() {
    float a = TAU * iTime / LOOP_SECONDS;
    return turn(vec3(1.0, 0.0, 0.0), 0.42 + 0.16 * sin(11.0 * a)) * turn(vec3(0.0, 0.0, 1.0), 0.22 + 0.10 * sin(7.0 * a))
        * turn(vec3(0.0, 1.0, 0.0), a * LOOP_SECONDS / SECONDS_PER_TURN);
}

struct Normals { mat3 view; vec2 cube; vec2 edge; };

Normals normals_of(Solid solid, mat3 view) {
    return Normals(view, normalize(vec2(1.0, solid.cube_split)), normalize(vec2(1.0, 1.0 - solid.twist)));
}

vec3 face_normal(Normals normals, int pair) {
    if (pair >= 12) return normals.view * (vec3((pair & 1) * 2 - 1, (pair & 2) - 1, 1.0) / CIRCUMRADIUS);
    float mirrored = pair % 6 < 3 ? 1.0 : -1.0;
    vec3 normal = pair < 6 ? vec3(0.0, normals.cube.x, mirrored * normals.cube.y) : vec3(mirrored * normals.edge.y, normals.edge.x, 0.0);
    int turns = pair % 3;
    return normals.view * (turns == 0 ? normal : turns == 1 ? normal.zxy : normal.yzx);
}

float face_distance(Solid solid, int pair) { return pair < 6 ? solid.cube_faces : pair < 12 ? solid.edge_faces : solid.corner_faces; }
