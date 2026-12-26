layout(location = 0) out vec3 normal;
layout(location = 1) out vec3 around;
layout(location = 2) out vec2 place;
layout(location = 3) flat out vec4 look;
layout(location = 4) flat out float inside;

const int SECTORS = 96, RINGS = 30, CORNERS_PER_RING = 2 * SECTORS + 4;
const float PAST_THE_MARGIN = 1.08;

void main() {
    int ring = gl_VertexIndex / CORNERS_PER_RING, corner = clamp(gl_VertexIndex % CORNERS_PER_RING - 1, 0, 2 * SECTORS + 1);
    bool inner = ring >= RINGS;
    Animal a = animal(gl_InstanceIndex);
    float u = float(ring % RINGS + (corner & 1)) / float(RINGS) * PAST_THE_MARGIN;
    u = max(u, 0.001);
    float angle = float(corner >> 1) / float(SECTORS) * TAU;
    Profile p = bell_profile(a.beats, u);
    float thickness = inner ? 0.065 * (1.0 - smoothstep(0.1, 0.95, u)) + 0.004 : 0.0;
    float radius = p.radius - thickness * sin(p.slope), height = p.height - thickness * cos(p.slope);
    mat3 body = frame(a, a.way);
    vec3 out_ = vec3(cos(angle), 0.0, sin(angle));
    normal = body * (out_ * sin(p.slope) + vec3(0.0, cos(p.slope), 0.0));
    around = body * vec3(-out_.z, 0.0, out_.x);
    place = vec2(u, angle);
    look = vec4(a.clearness, contraction(a.beats - 0.10), a.seed, a.size);
    inside = inner ? 1.0 : 0.0;
    gl_Position = to_screen(a, in_the_wake(a, vec3(out_.x * radius, height, out_.z * radius), 0.0));
}
