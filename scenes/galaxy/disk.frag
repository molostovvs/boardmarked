layout(location = 0) out vec4 light;

const int FLOWS_IN_LOOP = 16, OCTAVES = 6;
const float SHEAR_AT_BIRTH = 26.0;

float clouds(vec2 p, int seed) {
    float sum = 0.0, height = 0.5;
    for (int i = 0; i < OCTAVES; i++) {
        sum += height * smooth_noise(p, seed + i);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p;
        height *= 0.62;
    }
    return 0.5 + 0.95 * sum;
}

float filaments(vec2 p, int seed) {
    float sum = 0.0, height = 0.5;
    for (int i = 0; i < OCTAVES; i++) {
        float ridge = max(1.0 - 2.4 * abs(smooth_noise(p, seed + i)), 0.0);
        sum += height * ridge * ridge;
        p = mat2(1.7, 1.1, -1.1, 1.7) * p;
        height *= 0.62;
    }
    return sum / 1.08;
}

vec2 clouds_and_filaments(vec2 place, float r) {
    float flows = iTime / LOOP_SECONDS * float(FLOWS_IN_LOOP), seconds = LOOP_SECONDS / float(FLOWS_IN_LOOP);
    float speed = ORBIT_SPEED / (r + 0.16);
    vec2 sum = vec2(0.0);
    float squares = 0.0;
    for (int i = 0; i < 2; i++) {
        float progress = flows + 0.5 * float(i), age = fract(progress), weight = 1.0 - abs(2.0 * age - 1.0);
        int seed = 100 + 20 * (2 * (int(progress) % FLOWS_IN_LOOP) + i);
        vec2 p = rotation(-speed * (SHEAR_AT_BIRTH + age * seconds)) * place;
        vec2 warp = 0.9 * vec2(smooth_noise(p * 5.0, seed + 11), smooth_noise(p * 5.0, seed + 12));
        sum += weight * (vec2(clouds(p * 8.0 + 0.8 * warp, seed), filaments(p * 6.5 + 0.8 * warp, seed + 5)) - 0.5);
        squares += weight * weight;
    }
    return sum / sqrt(squares) + 0.5;
}

void main() {
    vec2 p = (2.0 * gl_FragCoord.xy - iResolution.xy) / iResolution.y - MIDDLE_ON_SCREEN;
    View v = view();
    vec3 ray = normalize(v.forward * FOCAL_LENGTH + v.right * p.x + v.up * p.y);
    vec3 at_plane = v.camera - ray * v.camera.z / ray.z;
    vec2 place = at_plane.xy;
    float r = length(place);

    vec3 round_camera = v.camera * vec3(1.0, 1.0, 1.55), round_ray = normalize(ray * vec3(1.0, 1.0, 1.55));
    float to_core = length(cross(round_camera, round_ray));
    float bulge = 0.80 * pow(1.0 + to_core * to_core / 0.0085, -1.15) + 0.16 * exp(-to_core / 0.26);
    float bulge_behind = smoothstep(0.22, -0.22, dot(place, normalize(v.forward.xy)));

    if (r > DISK_EDGE * 1.25) { light = vec4(bulge, 0.0, 0.0, 1.0); return; }
    float phase = arm_phase(rotation(-turn_of_pattern()) * place);
    vec2 gas = clouds_and_filaments(place, r);
    float edge = smoothstep(DISK_EDGE * 1.2, 0.8, r), arm = arms_at(phase, r);
    float knots = smoothstep(0.28, 0.85, gas.x);
    float old_light = 0.44 * exp(-r / 0.56) * edge * (0.55 + 0.6 * arm) * (0.8 + 0.4 * gas.x);
    float young_light = 1.10 * exp(-r / 0.85) * edge * smoothstep(0.05, 0.45, r) * (arm * (0.26 + 1.5 * knots * knots) + 0.16 * knots);

    float lane = exp(3.0 * (cos(phase + 1.0) - 1.0));
    float dust = (1.25 * lane + 0.24) * smoothstep(0.28, 1.0, gas.y) * smoothstep(0.03, 0.20, r) * mix(0.35, 1.0, smoothstep(1.4, 0.4, r));
    float through = exp(-3.4 * dust);
    float disk_through = mix(1.0, through, 0.86);
    light = vec4(bulge * mix(1.0, through, bulge_behind) + old_light * disk_through, young_light * disk_through, dust, through);
}
