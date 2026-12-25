// One instance is one edge of one solid, drawn as a rectangle that faces the screen.
layout(location = 0) out vec2 across;         // from the line, and along it beyond its ends, in pixels
layout(location = 1) flat out float len;      // length of the line in pixels
layout(location = 2) out vec2 look;           // brightness, half width in pixels

// The corners of an icosahedron, then of a dodecahedron around the same axes, all at distance 1.
const vec3 CORNERS[32] = vec3[32](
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
const ivec2 EDGES[60] = ivec2[60](
    ivec2(0, 1), ivec2(0, 2), ivec2(0, 5), ivec2(0, 6), ivec2(0, 7), ivec2(1, 2), ivec2(1, 3), ivec2(1, 7),
    ivec2(1, 8), ivec2(2, 4), ivec2(2, 6), ivec2(2, 8), ivec2(3, 7), ivec2(3, 8), ivec2(3, 9), ivec2(3, 11),
    ivec2(4, 6), ivec2(4, 8), ivec2(4, 9), ivec2(4, 10), ivec2(5, 6), ivec2(5, 7), ivec2(5, 10), ivec2(5, 11),
    ivec2(6, 10), ivec2(7, 11), ivec2(8, 9), ivec2(9, 10), ivec2(9, 11), ivec2(10, 11), ivec2(12, 20), ivec2(12, 21),
    ivec2(12, 22), ivec2(13, 21), ivec2(13, 25), ivec2(13, 26), ivec2(14, 22), ivec2(14, 23), ivec2(14, 27),
    ivec2(15, 25), ivec2(15, 27), ivec2(15, 29), ivec2(16, 20), ivec2(16, 24), ivec2(16, 28), ivec2(17, 24),
    ivec2(17, 26), ivec2(17, 31), ivec2(18, 23), ivec2(18, 28), ivec2(18, 30), ivec2(19, 29), ivec2(19, 30),
    ivec2(19, 31), ivec2(20, 26), ivec2(21, 27), ivec2(22, 28), ivec2(23, 29), ivec2(24, 30), ivec2(25, 31));

const float TAU = 6.2831853, LOOP = 900.0;
const float NEST = 0.794654;                  // corners of one solid touch the faces of the next larger one
const int FOCUS = 2;                          // the solid in the middle of the attention
const float DISTANCE = 4.6, NEAR = 0.3, ZOOM = 2.3, REACH = 16.0;

vec3 turn(vec3 p, vec3 axis, float angle) {
    float c = cos(angle);
    return p * c + cross(axis, p) * sin(angle) + axis * dot(axis, p) * (1.0 - c);
}

void main() {
    int solid = gl_InstanceIndex / 30, edge = gl_InstanceIndex % 30;
    ivec2 ends = EDGES[edge + 30 * (solid & 1)];
    float t = iTime / LOOP * TAU, size = 1.75 * pow(NEST, float(solid - FOCUS));

    // All solids turn together; on top of that each one turns a bit further than the one around it, and back.
    float further = float(solid - FOCUS) * param_twist * 0.4 * sin(3.0 * t + 1.0);
    vec3 axis = normalize(vec3(0.35, 1.0, 0.2)), p[2];
    for (int i = 0; i < 2; i++) {
        p[i] = CORNERS[ends[i]] * size;
        p[i] = turn(p[i], normalize(vec3(1.0, 0.3, -0.4)), further);
        p[i] = turn(p[i], axis, 3.0 * t + 0.6);
        p[i] = turn(p[i], vec3(0.0, 0.0, 1.0), 0.35 + 0.1 * sin(2.0 * t));
        p[i].z = DISTANCE - p[i].z;
    }
    if (max(p[0].z, p[1].z) < NEAR) { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); return; }
    if (p[0].z < NEAR) p[0] = mix(p[0], p[1], (NEAR - p[0].z) / (p[1].z - p[0].z));
    if (p[1].z < NEAR) p[1] = mix(p[1], p[0], (NEAR - p[1].z) / (p[0].z - p[1].z));

    vec2 center = vec2(0.58, 0.5) * iResolution.xy, a = center + p[0].xy / p[0].z * ZOOM * 0.5 * iResolution.y,
         b = center + p[1].xy / p[1].z * ZOOM * 0.5 * iResolution.y;
    vec2 along = b - a;
    len = length(along);
    along /= max(len, 1e-3);
    vec2 side = vec2(-along.y, along.x);

    float z = p[gl_VertexIndex & 1].z, unit = iResolution.y / 1440.0;
    float blur = 14.0 * smoothstep(0.3, 2.2, log2(DISTANCE / z));
    look.y = (0.65 + 0.7 * blur) * unit;
    float reach = 2.0 * look.y + (1.0 + REACH) * unit;
    // Farther edges are darker, and so are the solids that are much larger or smaller than the one in focus.
    look.x = exp(-0.62 * (z - DISTANCE + 0.9)) * exp(-0.07 * float((solid - FOCUS) * (solid - FOCUS))) / (1.0 + blur * 1.6);

    across = vec2(gl_VertexIndex > 1 ? reach : -reach, (gl_VertexIndex & 1) == 0 ? -reach : len + reach);
    vec2 pixel = a + along * across.y + side * across.x;
    gl_Position = vec4(pixel / iResolution.xy * 2.0 - 1.0, 0.0, 1.0);
}
