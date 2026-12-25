layout(location = 0) out vec2 across_along;
layout(location = 1) flat out float length_pixels;
layout(location = 2) out float half_width;
layout(location = 3) out vec3 light;

const int LINES_PER_CELL = 32, EDGES = 12;
const float NEAREST = 0.4, HALF_WIDTH = 0.013, THINNEST_HALF_WIDTH_PIXELS = 0.8, GLOW_REACH = 4.0;
const vec3 INNER_END_OF_STRUT = vec3(0.111, 0.35, 0.0), OUTER_END_OF_STRUT = vec3(0.726, 0.35, 0.9);

vec3 cube_corner(int edge, float end) {
    vec2 side = vec2(edge & 1, (edge >> 1) & 1) * 2.0 - 1.0;
    int axis = edge >> 2;
    return axis == 0 ? vec3(end, side) : axis == 1 ? vec3(side.x, end, side.y) : vec3(side, end);
}

vec3 strut_end(int strut, float end) {
    vec3 mirror = vec3(strut & 1, (strut >> 1) & 1, (strut >> 2) & 1) * 2.0 - 1.0;
    return mirror * (end < 0.0 ? INNER_END_OF_STRUT : OUTER_END_OF_STRUT);
}

vec3 line_end(int line, float end) {
    if (line < EDGES) return HALF_CUBE * cube_corner(line, end);
    if (line < 2 * EDGES) return 0.5 * HALF_CUBE * cube_corner(line - EDGES, end);
    return strut_end(line - 2 * EDGES, end);
}

float strength(int line, float z) {
    if (line < EDGES) return 1.0;
    return line < 2 * EDGES ? 0.75 * smoothstep(19.0, 7.0, z) : 0.6 * smoothstep(14.0, 5.0, z);
}

vec3 tumble(vec3 p, Cell cell) {
    float turns_per_loop = round((cell.random - 0.5) * 12.0);
    p.yz = rotation(5.0 * loop_angle() + cell.random * 6.0) * p.yz;
    p.xy = rotation(turns_per_loop * loop_angle() + cell.random * 40.0) * p.xy;
    return p;
}

vec3 cut_at_nearest(vec3 p, vec3 other_end) {
    return p.z < NEAREST ? mix(p, other_end, (NEAREST - p.z) / (other_end.z - p.z)) : p;
}

vec2 to_pixel(vec3 p) { return 0.5 * iResolution.xy + p.xy / p.z * FOCAL_LENGTH * 0.5 * iResolution.y; }

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    int line = gl_InstanceIndex % LINES_PER_CELL;
    Cell cell = nth_cell_from_near_to_far(gl_InstanceIndex / LINES_PER_CELL);
    if (!cell.visible) return;

    vec3 a = cell.center + to_camera(tumble(line_end(line, -1.0), cell));
    vec3 b = cell.center + to_camera(tumble(line_end(line, 1.0), cell));
    if (max(a.z, b.z) < NEAREST) return;
    a = cut_at_nearest(a, b);
    b = cut_at_nearest(b, a);

    vec2 start = to_pixel(a), along = to_pixel(b) - start;
    length_pixels = length(along);
    along /= max(length_pixels, 1e-3);

    float z = (gl_VertexIndex & 1) == 0 ? a.z : b.z;
    float wanted_half_width = HALF_WIDTH / z * FOCAL_LENGTH * 0.5 * iResolution.y;
    half_width = max(wanted_half_width, THINNEST_HALF_WIDTH_PIXELS);
    light = cell.color * param_brightness * strength(line, z) * fog(z) * wanted_half_width / half_width;

    float margin = GLOW_REACH * half_width;
    across_along = vec2(gl_VertexIndex > 1 ? margin : -margin, (gl_VertexIndex & 1) == 0 ? -margin : length_pixels + margin);
    vec2 pixel = start + along * across_along.y + vec2(-along.y, along.x) * across_along.x;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
