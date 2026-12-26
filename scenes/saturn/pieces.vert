layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 shape;
layout(location = 2) flat out vec4 look;
layout(location = 3) flat out mat3 tumbled;

const int LANES = 100, PIECES_PER_LANE = 130, PIECES_PER_SIZE = LANES * PIECES_PER_LANE, MOON = 0;
const float RADIUS_IN_CELL = 0.135, MOON_APPEARS_AT = 2.6, MOON_IS_WHOLE_AT = 2.2, DISK_THICKNESS = 0.010, OPACITY_HERE = 0.42;

void leave_out() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }

vec3 in_rings(float r, float along, float height) {
    float angle = along / -CAMERA.y;
    return vec3(r * vec2(-sin(angle), -cos(angle)), height);
}

mat3 turned(vec3 axis, float angle) {
    float c = cos(angle), s = sin(angle);
    vec3 a = axis * (1.0 - c);
    return mat3(a * axis.x + vec3(c, s * axis.z, -s * axis.y), a * axis.y + vec3(-s * axis.z, c, s * axis.x), a * axis.z + vec3(s * axis.y, -s * axis.x, c));
}

void main() {
    int instance = gl_InstanceIndex - 1, size = instance / PIECES_PER_SIZE, in_size = instance % PIECES_PER_SIZE;
    int lane = LANES - 1 - in_size / PIECES_PER_LANE, piece = in_size % PIECES_PER_LANE;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;

    float cell = SMALLEST_CELL * pow(SIZE_STEP, float(size)), reach = cell * CELLS_IN_REACH;
    float inward = (float(lane) - 1.0) * cell;
    float right_edge = iResolution.x / iResolution.y / FOCAL_LENGTH;
    float widest_right = tan(atan(right_edge) - LOOKS_LEFT_OF_PLANET);
    int cells_in_loop = int(round(FLOW_IN_LOOP / cell * (1.0 + 0.10 * (hash(ivec2(lane, size + 40)) - 0.5))));
    float flowed = float(cells_in_loop) * iTime / LOOP_SECONDS;
    float first = floor(-inward * widest_right / cell - 2.0 + flowed);
    int column = int(first) + piece;
    ivec2 id = ivec2(lane * 8 + size, (column + cells_in_loop) % cells_in_loop);

    float along = (float(column) + hash(id + 100) - flowed) * cell;
    float r = -CAMERA.y - inward + (hash(id + 200) - 0.5) * cell;
    float scatter = hash(id + 300) * 2.0 - 1.0, bigness = hash(id + 400);
    float radius = cell * RADIUS_IN_CELL * mix(0.35, 1.9, bigness * bigness * bigness * bigness);
    float height = DISK_THICKNESS * scatter * scatter * scatter * 3.0;

    float density = OPACITY_HERE * (1.0 - share_of_gap(r, along, 0.001)) * clumps(r, along);
    vec3 world = in_rings(r, along, height), center = on_screen(world);
    float share = 1.0 - smoothstep(0.55, 0.98, length(world - CAMERA) / reach);
    radius *= smoothstep(0.0, 0.12, density * 1.5 * param_ice - hash(id + 500));
    bool exists = r > 2.03 && center.z > 0.03 && share > 0.0 && radius > 0.0;
    if (gl_InstanceIndex == MOON) {
        id = ivec2(5, 3);
        radius = MOON_RADIUS;
        world = in_rings(GAP, moon_in_view(), 0.0);
        center = on_screen(world);
        share = smoothstep(MOON_APPEARS_AT, MOON_IS_WHOLE_AT, moon_in_view());
        exists = true;
    }
    if (!exists) { leave_out(); return; }

    float radius_on_screen = radius * FOCAL_LENGTH / center.z, pixels = radius_on_screen * 0.5 * iResolution.y;
    float drawn_pixels = max(pixels, 0.9);
    share *= pixels * pixels / (drawn_pixels * drawn_pixels);
    shape = vec4(hash(id + 600), hash(id + 700), hash(id + 800), drawn_pixels);
    look = vec4(share, sunlight_behind_planet(world), hash(id + 900), float(gl_InstanceIndex == MOON));
    vec3 axis = normalize(vec3(hash(id + 1000), hash(id + 1100), hash(id + 1200)) - 0.5 + 1e-4);
    float turns = round((hash(id + 1300) - 0.5) * 90.0);
    tumbled = turned(axis, TAU * hash(id + 1400) + turns * loop_angle());
    vec2 middle = center.xy / center.z;
    vec2 p = middle + corner * (drawn_pixels * 1.25 + 1.0) * 2.0 / iResolution.y;
    corner *= 1.25 + 1.0 / drawn_pixels;
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
