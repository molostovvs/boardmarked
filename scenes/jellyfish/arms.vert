layout(location = 0) out vec3 normal;
layout(location = 1) out vec3 place;
layout(location = 2) flat out float clearness;

const int ARMS = 4, FRILLS = 2, ACROSS = 14, ALONG = 320, STRIPS = ARMS * FRILLS * ACROSS, CORNERS_PER_STRIP = 2 * ALONG + 4;

float length_of_arms() { return 0.8 + 0.5 * param_tentacles; }

vec3 arm(Animal a, int which, int frill, float along, float across) {
    float way = along * length_of_arms(), turn = float(which), leaf = float(frill);
    float beat = smooth_contraction(a.beats - 0.12), breath = smooth_contraction(a.beats - 0.12 - way / a.stroke_length * 0.85);
    float angle = (turn + 0.5) / float(ARMS) * TAU + 0.9 * way + 0.3 * sin(1.7 * way + a.seed + turn * 2.0);
    float radius = mix(0.05, 0.11 + 0.05 * sin(2.1 * way + 1.9 * turn + a.seed), smoothstep(0.0, 0.5, way)) * (1.2 - 0.45 * breath);
    float seed = a.seed * 3.0 + turn * 1.7 + leaf * 2.6 + (across < 0.0 ? 1.3 : 0.0), trunk = a.seed * 3.0 + turn * 1.7 + leaf * 2.6;
    float width = (0.04 + 0.13 * smoothstep(0.0, 0.35, way)) * pow(max(1.0 - along, 0.0), 0.8) * (0.75 + 0.25 * sin(6.0 * way + trunk));

    float curl = 12.0 * way + seed + 1.1 * sin(3.1 * way + seed), crimp = 34.0 * way + 2.0 * seed + 1.4 * sin(7.0 * way + seed);
    float lace = 60.0 * way + 3.0 * seed + 1.6 * sin(15.0 * way + seed);
    float edge2 = across * across;
    float lifted = 0.30 * edge2 * sin(curl) + 0.50 * edge2 * sin(crimp) + 0.26 * edge2 * edge2 * sin(lace);
    float spread = across * (0.85 + 0.15 * sin(9.0 * way + 2.0 * trunk)) + sign(across) * edge2 * (0.22 * cos(crimp) + 0.12 * edge2 * cos(lace));
    float facing = angle + 0.5 * leaf / float(FRILLS) * TAU + 0.8 * sin(2.3 * way + trunk);
    vec2 leafward = vec2(cos(facing), sin(facing)), beside = vec2(-leafward.y, leafward.x);
    vec2 p = vec2(cos(angle), sin(angle)) * radius + width * (leafward * spread + beside * lifted);
    float height = -0.30 - way + 0.05 * (breath - beat);
    return in_the_wake(a, vec3(p.x, height, p.y), way);
}

void main() {
    int strip = gl_VertexIndex / CORNERS_PER_STRIP, corner = clamp(gl_VertexIndex % CORNERS_PER_STRIP - 1, 0, 2 * ALONG + 1);
    Animal a = animal(gl_InstanceIndex);
    int frill = strip / ACROSS, which = frill / FRILLS;
    float along = float(corner >> 1) / float(ALONG), across = float(strip % ACROSS + (corner & 1)) / float(ACROSS) * 2.0 - 1.0;
    vec3 p = arm(a, which, frill % FRILLS, along, across);
    vec3 down = arm(a, which, frill % FRILLS, along + 0.001, across) - p,
        sideways = arm(a, which, frill % FRILLS, along, across + 0.02) - p;
    normal = normalize(cross(down, sideways) + vec3(0.0, 0.0, 1e-9));
    place = vec3(along, across, along * length_of_arms() + 5.0 * float(frill));
    clearness = a.clearness;
    gl_Position = to_screen(a, p);
}
