// One instance is one strand: a thin line on the skin of a tube that follows a torus knot.
layout(location = 0) out float across;        // from the middle of the line, in pixels
layout(location = 1) out float light;

const float TAU = 6.2831853, LOOP = 900.0;
const float PIECES = 900.0;                   // vertices / 2 - 1 in scene.toml
const float TURNS = 2.0, DIPS = 3.0;          // of the knot: around the ring, and through its hole
const float DEPTH = 0.48, TUBE = 0.25;        // of the dips, radius of the tube; the ring has radius 1
const float DISTANCE = 4.2, ZOOM = 2.3;
const float REACH = 2.0;                      // half width of the drawn strip in pixels, with its soft edges

vec3 knot(float s) {
    return vec3((1.0 + DEPTH * cos(DIPS * s)) * vec2(cos(TURNS * s), sin(TURNS * s)), DEPTH * sin(DIPS * s));
}

vec3 turn(vec3 p, vec3 axis, float angle) {
    float c = cos(angle);
    return p * c + cross(axis, p) * sin(angle) + axis * dot(axis, p) * (1.0 - c);
}

// All turns are whole numbers per loop, so the end of the loop meets its start.
vec3 view(vec3 p) {
    float t = iTime / LOOP * TAU;
    p = turn(p, vec3(0.0, 0.0, 1.0), 2.0 * t);
    return turn(p, normalize(vec3(1.0, 0.25, 0.0)), 0.9 + 0.55 * sin(3.0 * t));
}

// A point of this strand; `normal` points out of the tube.
vec3 strand(float s, out vec3 normal) {
    vec3 along = normalize(knot(s + 0.001) - knot(s - 0.001));
    vec3 out_of_ring = vec3(cos(DIPS * s) * vec2(cos(TURNS * s), sin(TURNS * s)), sin(DIPS * s));
    float angle = TAU * float(gl_InstanceIndex) / float(param_strands) + 3.0 * s + 6.0 * iTime / LOOP * TAU;
    normal = out_of_ring * cos(angle) + cross(along, out_of_ring) * sin(angle);
    return view(knot(s) + TUBE * normal);
}

vec2 to_pixel(vec3 p) {
    return vec2(0.55, 0.5) * iResolution.xy + p.xy / (DISTANCE - p.z) * ZOOM * 0.5 * iResolution.y;
}

void main() {
    float s = float(gl_VertexIndex >> 1) / PIECES * TAU;
    vec3 normal, unused, p = strand(s, normal);
    vec2 pixel = to_pixel(p), along = normalize(to_pixel(strand(s + 0.002, unused)) - pixel);

    normal = view(normal);
    vec3 to_viewer = normalize(vec3(0.0, 0.0, DISTANCE) - p);
    float front = smoothstep(-0.25, 0.7, dot(normal, to_viewer));
    float lamp = 0.5 + 0.5 * dot(normal, normalize(vec3(-0.5, 0.65, 0.6)));
    light = mix(0.06, 0.2 + 1.1 * lamp * lamp, front) * exp(0.7 * (p.z - 0.35));

    across = (gl_VertexIndex & 1) == 0 ? -REACH : REACH;
    pixel += vec2(-along.y, along.x) * across;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
