layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 light;
layout(location = 2) flat out float halation;

const int CLUSTERS = 2600, HALO = 2600, FOREGROUND = 420;
const float SMALLEST_RADIUS = 1.15;

struct Star { vec3 place; float brightness, radius, warmth; bool in_disk; };

float turns_in_loop(float r, float chance) {
    float turns = ORBIT_SPEED / (r + CORE_OF_ORBITS) * LOOP_SECONDS / TAU;
    return floor(turns + chance);
}

Star disk_star(int id, bool cluster) {
    float in_radius = hash(ivec2(id, 1)), start = hash(ivec2(id, 2)), luck = hash(ivec2(id, 3));
    float r = cluster ? mix(0.16, 1.55, pow(in_radius, 0.85)) : -0.72 * log(1.0 - 0.92 * in_radius) + 0.03;
    float angle = TAU * (start + turns_in_loop(r, hash(ivec2(id, 4))) * iTime / LOOP_SECONDS);
    vec2 in_pattern = r * vec2(cos(angle - turn_of_pattern()), sin(angle - turn_of_pattern()));
    float phase = smooth_arm_phase(in_pattern), pull = 0.45 * smoothstep(0.08, 0.35, r);
    float bunched = angle - pull * sin(phase) / ARMS;
    float arm = arms_at(phase - pull * sin(phase), r);
    float height = (hash(ivec2(id, 5)) + hash(ivec2(id, 6)) - 1.0) * 0.035;

    Star s;
    s.place = vec3(r * vec2(cos(bunched), sin(bunched)), height);
    s.in_disk = true;
    float rare = luck * luck * luck * luck;
    if (cluster) {
        s.brightness = (0.08 + 0.60 * rare) * arm * arm;
        s.radius = 1.6 + 2.6 * rare;
        s.warmth = 0.25 * hash(ivec2(id, 7));
    } else {
        s.brightness = (0.085 + 0.62 * pow(luck, 14.0)) * (0.30 + 1.25 * arm) * mix(0.25, 1.0, smoothstep(0.05, 0.45, r));
        s.radius = SMALLEST_RADIUS + 0.7 * pow(luck, 14.0);
        s.warmth = clamp(0.95 - 1.3 * r + 0.8 * (hash(ivec2(id, 7)) - 0.5) - 0.3 * arm, 0.0, 1.0);
    }
    return s;
}

Star halo_star(int id) {
    float z = 2.0 * hash(ivec2(id, 11)) - 1.0, angle = TAU * (hash(ivec2(id, 12)) + (hash(ivec2(id, 13)) < 0.5 ? -1.0 : 1.0) * iTime / LOOP_SECONDS);
    float r = 0.12 + 1.9 * pow(hash(ivec2(id, 14)), 1.7), luck = hash(ivec2(id, 15));
    Star s;
    s.place = r * vec3(sqrt(1.0 - z * z) * vec2(cos(angle), sin(angle)), 0.85 * z);
    s.brightness = 0.10 + 0.40 * luck * luck * luck * luck;
    s.radius = SMALLEST_RADIUS;
    s.warmth = 0.7;
    s.in_disk = false;
    return s;
}

void main() {
    int id = gl_InstanceIndex;
    View v = view();
    Star s;
    vec2 middle;
    if (id < FOREGROUND) {
        float luck = pow(hash(ivec2(id, 22)), 16.0);
        middle = foreground_place(id);
        s = Star(vec3(0.0), 0.12 + 0.80 * luck, SMALLEST_RADIUS + 2.2 * luck, hash(ivec2(id, 25)), false);
    } else {
        id -= FOREGROUND;
        if (id < HALO) s = halo_star(id);
        else s = disk_star(id, id < HALO + CLUSTERS);
        vec3 p = on_screen(v, s.place);
        middle = p.xy / p.z;
        if (s.in_disk) {
            vec2 uv = vec2(middle.x * iResolution.y / iResolution.x, middle.y) * 0.5 + 0.5;
            vec4 galaxy = textureLod(iChannel0, uv, 0.0);
            s.brightness *= mix(1.0, galaxy.a, 0.85) * (0.50 + 1.15 * smoothstep(0.02, 0.45, galaxy.g) + 0.5 * smoothstep(0.1, 0.5, galaxy.r));
        }
    }
    float unit = iResolution.y / 1440.0, radius = s.radius * unit;
    s.brightness = min(s.brightness, 0.85) * param_brightness;
    vec3 tint = mix(param_arms, param_core, s.warmth);
    light = vec4(mix(tint, vec3(1.0), 0.15) * s.brightness, s.brightness);
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    halation = gl_InstanceIndex < FOREGROUND ? smoothstep(1.7, 3.2, s.radius) : 0.0;
    float reach = mix(2.4, 12.0, step(0.001, halation));
    vec2 p = middle + corner * reach * radius * 2.0 / iResolution.y;
    corner *= reach;
    gl_Position = s.brightness < 0.008 ? vec4(0.0, 0.0, 0.0, 1.0) : vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
