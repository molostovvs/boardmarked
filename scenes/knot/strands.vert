layout(location = 0) out float pixels_from_middle;
layout(location = 1) out float light;

const float TAU = 6.2831853, LOOP_SECONDS = 450.0;
const float PIECES_PER_STRAND = 900.0, HALF_STRIP_PIXELS = 2.0;
const float TURNS_AROUND_RING = 2.0, TURNS_THROUGH_HOLE = 3.0;
const float WINDING = 0.48, TUBE = 0.25;
const float CAMERA_DISTANCE = 4.2, ZOOM = 2.3;
const vec3 LAMP = normalize(vec3(-0.5, 0.65, 0.6));

float whole_turns(float count) {
    return count * iTime / LOOP_SECONDS * TAU;
}

vec3 out_of_ring(float s) {
    float around = TURNS_AROUND_RING * s, through = TURNS_THROUGH_HOLE * s;
    return vec3(cos(through) * vec2(cos(around), sin(around)), sin(through));
}

vec3 knot(float s) {
    float around = TURNS_AROUND_RING * s;
    return vec3(cos(around), sin(around), 0.0) + WINDING * out_of_ring(s);
}

vec3 rotate(vec3 p, vec3 axis, float angle) {
    float c = cos(angle);
    return p * c + cross(axis, p) * sin(angle) + axis * dot(axis, p) * (1.0 - c);
}

vec3 seen_by_camera(vec3 p) {
    p = rotate(p, vec3(0.0, 0.0, 1.0), whole_turns(2.0));
    return rotate(p, normalize(vec3(1.0, 0.25, 0.0)), 0.9 + 0.55 * sin(whole_turns(3.0)));
}

vec3 normal_of_tube(float s) {
    vec3 along = normalize(knot(s + 0.001) - knot(s - 0.001)), outward = out_of_ring(s);
    float strand = TAU * float(gl_InstanceIndex) / float(param_strands), angle = strand + 3.0 * s + whole_turns(6.0);
    return outward * cos(angle) + cross(along, outward) * sin(angle);
}

vec3 strand(float s) {
    return seen_by_camera(knot(s) + TUBE * normal_of_tube(s));
}

vec2 to_pixel(vec3 p) {
    return vec2(0.55, 0.5) * iResolution.xy + p.xy / (CAMERA_DISTANCE - p.z) * ZOOM * 0.5 * iResolution.y;
}

float light_on(vec3 p, vec3 normal) {
    vec3 to_camera = normalize(vec3(0.0, 0.0, CAMERA_DISTANCE) - p);
    float front = smoothstep(-0.25, 0.7, dot(normal, to_camera)), lamp = 0.5 + 0.5 * dot(normal, LAMP);
    float nearer_is_brighter = exp(0.7 * (p.z - 0.35));
    return mix(0.06, 0.2 + 1.1 * lamp * lamp, front) * nearer_is_brighter;
}

void main() {
    float s = float(gl_VertexIndex >> 1) / PIECES_PER_STRAND * TAU;
    vec3 p = strand(s);
    vec2 pixel = to_pixel(p), along = normalize(to_pixel(strand(s + 0.002)) - pixel);
    light = light_on(p, seen_by_camera(normal_of_tube(s)));
    pixels_from_middle = (gl_VertexIndex & 1) == 0 ? -HALF_STRIP_PIXELS : HALF_STRIP_PIXELS;
    pixel += vec2(-along.y, along.x) * pixels_from_middle;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
