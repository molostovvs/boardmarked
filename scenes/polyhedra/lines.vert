layout(location = 0) out vec2 pixels_across_along;
layout(location = 1) flat out float length_pixels;
layout(location = 2) out float brightness;
layout(location = 3) out float half_width_pixels;

const vec3 ICOSAHEDRON_THEN_DODECAHEDRON_CORNERS[32] = vec3[32](
    vec3(0.0, 0.525731, 0.850651), vec3(0.525731, 0.850651, 0.0), vec3(0.850651, 0.0, 0.525731),
    vec3(0.0, 0.525731, -0.850651), vec3(0.525731, -0.850651, 0.0), vec3(-0.850651, 0.0, 0.525731),
    vec3(0.0, -0.525731, 0.850651), vec3(-0.525731, 0.850651, 0.0), vec3(0.850651, 0.0, -0.525731),
    vec3(0.0, -0.525731, -0.850651), vec3(-0.525731, -0.850651, 0.0), vec3(-0.850651, 0.0, -0.525731),
    vec3(0.577350, 0.577350, 0.577350), vec3(0.577350, 0.577350, -0.577350), vec3(0.577350, -0.577350, 0.577350),
    vec3(0.577350, -0.577350, -0.577350), vec3(-0.577350, 0.577350, 0.577350), vec3(-0.577350, 0.577350, -0.577350),
    vec3(-0.577350, -0.577350, 0.577350), vec3(-0.577350, -0.577350, -0.577350), vec3(0.0, 0.934172, 0.356822),
    vec3(0.934172, 0.356822, 0.0), vec3(0.356822, 0.0, 0.934172), vec3(0.0, -0.934172, 0.356822),
    vec3(-0.934172, 0.356822, 0.0), vec3(0.356822, 0.0, -0.934172), vec3(0.0, 0.934172, -0.356822),
    vec3(0.934172, -0.356822, 0.0), vec3(-0.356822, 0.0, 0.934172), vec3(0.0, -0.934172, -0.356822),
    vec3(-0.934172, -0.356822, 0.0), vec3(-0.356822, 0.0, -0.934172));
const ivec2 ICOSAHEDRON_THEN_DODECAHEDRON_EDGES[60] = ivec2[60](
    ivec2(0, 1), ivec2(0, 2), ivec2(0, 5), ivec2(0, 6), ivec2(0, 7), ivec2(1, 2), ivec2(1, 3), ivec2(1, 7),
    ivec2(1, 8), ivec2(2, 4), ivec2(2, 6), ivec2(2, 8), ivec2(3, 7), ivec2(3, 8), ivec2(3, 9), ivec2(3, 11),
    ivec2(4, 6), ivec2(4, 8), ivec2(4, 9), ivec2(4, 10), ivec2(5, 6), ivec2(5, 7), ivec2(5, 10), ivec2(5, 11),
    ivec2(6, 10), ivec2(7, 11), ivec2(8, 9), ivec2(9, 10), ivec2(9, 11), ivec2(10, 11), ivec2(12, 20), ivec2(12, 21),
    ivec2(12, 22), ivec2(13, 21), ivec2(13, 25), ivec2(13, 26), ivec2(14, 22), ivec2(14, 23), ivec2(14, 27),
    ivec2(15, 25), ivec2(15, 27), ivec2(15, 29), ivec2(16, 20), ivec2(16, 24), ivec2(16, 28), ivec2(17, 24),
    ivec2(17, 26), ivec2(17, 31), ivec2(18, 23), ivec2(18, 28), ivec2(18, 30), ivec2(19, 29), ivec2(19, 30),
    ivec2(19, 31), ivec2(20, 26), ivec2(21, 27), ivec2(22, 28), ivec2(23, 29), ivec2(24, 30), ivec2(25, 31));

const float TAU = 6.2831853, LOOP_SECONDS = 900.0;
const float SIZE_WITH_CORNERS_ON_FACES_OF_NEXT = 0.794654;
const int EDGES_PER_SOLID = 30, SOLID_IN_FOCUS = 2;
const float CAMERA_DISTANCE = 4.6, NEAREST = 0.3, ZOOM = 2.3, HALO_PIXELS = 16.0;

vec3 rotate(vec3 p, vec3 axis, float angle) {
    float c = cos(angle);
    return p * c + cross(axis, p) * sin(angle) + axis * dot(axis, p) * (1.0 - c);
}

vec3 from_camera(vec3 corner, float loop_angle, float twist) {
    vec3 p = rotate(corner, normalize(vec3(1.0, 0.3, -0.4)), twist);
    p = rotate(p, normalize(vec3(0.35, 1.0, 0.2)), 3.0 * loop_angle + 0.6);
    p = rotate(p, vec3(0.0, 0.0, 1.0), 0.35 + 0.1 * sin(2.0 * loop_angle));
    return vec3(p.xy, CAMERA_DISTANCE - p.z);
}

vec3 cut_at_nearest(vec3 p, vec3 other_end) {
    return p.z < NEAREST ? mix(p, other_end, (NEAREST - p.z) / (other_end.z - p.z)) : p;
}

vec2 to_pixel(vec3 p) {
    return vec2(0.58, 0.5) * iResolution.xy + p.xy / p.z * ZOOM * 0.5 * iResolution.y;
}

void main() {
    int solid = gl_InstanceIndex / EDGES_PER_SOLID, edge = gl_InstanceIndex % EDGES_PER_SOLID, from_focus = solid - SOLID_IN_FOCUS;
    ivec2 ends = ICOSAHEDRON_THEN_DODECAHEDRON_EDGES[edge + EDGES_PER_SOLID * (solid & 1)];
    float loop_angle = iTime / LOOP_SECONDS * TAU, size = 1.75 * pow(SIZE_WITH_CORNERS_ON_FACES_OF_NEXT, float(from_focus));
    float twist = float(from_focus) * param_twist * 0.4 * sin(3.0 * loop_angle + 1.0);

    vec3 a = from_camera(ICOSAHEDRON_THEN_DODECAHEDRON_CORNERS[ends.x] * size, loop_angle, twist);
    vec3 b = from_camera(ICOSAHEDRON_THEN_DODECAHEDRON_CORNERS[ends.y] * size, loop_angle, twist);
    if (max(a.z, b.z) < NEAREST) { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); return; }
    a = cut_at_nearest(a, b);
    b = cut_at_nearest(b, a);

    vec2 start = to_pixel(a), along = to_pixel(b) - start;
    length_pixels = length(along);
    along /= max(length_pixels, 1e-3);
    vec2 side = vec2(-along.y, along.x);

    float z = (gl_VertexIndex & 1) == 0 ? a.z : b.z, unit = iResolution.y / 1440.0;
    float blur = 14.0 * smoothstep(0.3, 2.2, log2(CAMERA_DISTANCE / z));
    half_width_pixels = (0.65 + 0.7 * blur) * unit;
    brightness = exp(-0.62 * (z - CAMERA_DISTANCE + 0.9)) * exp(-0.07 * float(from_focus * from_focus)) / (1.0 + blur * 1.6);

    float margin = 2.0 * half_width_pixels + (1.0 + HALO_PIXELS) * unit;
    pixels_across_along = vec2(gl_VertexIndex > 1 ? margin : -margin, (gl_VertexIndex & 1) == 0 ? -margin : length_pixels + margin);
    vec2 pixel = start + along * pixels_across_along.y + side * pixels_across_along.x;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
