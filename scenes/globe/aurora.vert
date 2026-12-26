layout(location = 0) out vec3 place;
layout(location = 1) out vec2 across;
layout(location = 2) out float light;
layout(location = 3) flat out float diffuse;

const int VERTICES_OF_OVAL = 1202;
const vec3 MAGNETIC_POLE = vec3(-0.15433, 0.98686, 0.04807);
const float SECONDS_PER_CHANGE = 14.0;

float changing_noise(float turn, int cells, int row_seed) {
    int changes = int(round(LOOP_SECONDS / SECONDS_PER_CHANGE));
    float moment = iTime / LOOP_SECONDS * float(changes), along = turn * float(cells);
    int cell = int(floor(along)), row = int(moment);
    vec2 f = vec2(fract(along), fract(moment));
    f = f * f * (3.0 - 2.0 * f);
    ivec2 here = ivec2(cell % cells, row_seed), beside = ivec2((cell + 1) % cells, row_seed);
    ivec2 now = ivec2(0, row % changes), next = ivec2(0, (row + 1) % changes);
    return mix(mix(hash(here + now), hash(beside + now), f.x), mix(hash(here + next), hash(beside + next), f.x), f.y);
}

vec2 on_screen(vec3 p) {
    return GLOBE_CENTER + GLOBE_RADIUS * p.xy / (CAMERA_DISTANCE - p.z) / APPARENT_RADIUS;
}

vec3 above_earth(float turn, float from_pole, float height) {
    vec3 side = normalize(cross(MAGNETIC_POLE, vec3(0.0, 0.0, 1.0))), front = cross(side, MAGNETIC_POLE);
    vec3 earth = MAGNETIC_POLE * cos(from_pole) + sin(from_pole) * (side * cos(TAU * turn) + front * sin(TAU * turn));
    earth.xz = turned(earth.xz, longitude_below_camera());
    return view_from_earth(earth) * (1.0 + height);
}

void main() {
    float turn = float(gl_VertexIndex >> 1) / float(VERTICES_OF_OVAL / 2 - 1);
    float edge = float(gl_VertexIndex & 1);
    float sheet = float(gl_InstanceIndex);
    int seed = 5000 * gl_InstanceIndex;
    diffuse = gl_InstanceIndex == 0 ? 1.0 : 0.0;
    float folds = 0.030 * (changing_noise(turn, 9, seed) - 0.5) + 0.018 * (changing_noise(turn, 37, seed + 1000) - 0.5) + 0.006 * (changing_noise(turn, 140, seed + 2000) - 0.5);
    float from_pole = 0.375 + 0.028 * (sheet - 1.5) + folds;
    float height = 0.045 * edge;
    if (diffuse > 0.5) {
        from_pole = 0.385 + 0.5 * folds + 0.075 * (edge * 2.0 - 1.0);
        height = 0.012;
    }
    vec3 p = above_earth(turn, from_pole, height);
    float patches = smoothstep(0.30, 0.85, changing_noise(turn, 11, seed + 3000));
    float rays = 0.25 + 0.75 * changing_noise(turn, 190, seed + 4000);
    float night = smoothstep(0.05, -0.30, dot(p, SUN));
    float step_on_screen = distance(on_screen(p), on_screen(above_earth(turn + 1.0 / 600.0, from_pole, height)));
    float seen_from_the_side = smoothstep(0.0, 0.006, step_on_screen);
    light = param_aurora * night * patches * mix(rays * seen_from_the_side, 0.35, diffuse);
    place = p;
    across = vec2(turn, edge);
    vec2 screen = on_screen(p);
    gl_Position = vec4(screen.x * iResolution.y / iResolution.x, screen.y, 0.0, 1.0);
}
