const float TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const float BELL_DEPTH = 0.62;
const int MOST_ANIMALS = 10;

struct Kind { float size; float clearness; float passes; float beats_per_pass; float start; float lane; };

const Kind KIND[MOST_ANIMALS] = Kind[](
    Kind(0.62, 1.00, 15.0, 23.0, 0.10, 0.27),
    Kind(0.44, 0.82, 15.0, 28.0, 0.60, 0.80),
    Kind(0.19, 0.42, 12.0, 44.0, 0.35, 0.55),
    Kind(0.30, 0.62, 15.0, 33.0, 0.33, 0.60),
    Kind(0.12, 0.30, 9.0, 56.0, 0.30, 0.38),
    Kind(0.24, 0.52, 12.0, 38.0, 0.85, 0.08),
    Kind(0.15, 0.35, 9.0, 50.0, 0.72, 0.90),
    Kind(0.36, 0.70, 15.0, 30.0, 0.08, 0.95),
    Kind(0.10, 0.25, 9.0, 60.0, 0.05, 0.22),
    Kind(0.27, 0.55, 12.0, 36.0, 0.58, 0.40));

struct Animal {
    float size, clearness, seed;
    float beats, stroke_length, way;
    vec2 middle, heading;
    vec4 bend;
    float lean;
};

vec4 random(int a, int b) {
    uvec4 v = uvec4(a, b, a + 7 * b, 91) * 1664525u + 1013904223u;
    v += v.yzxy * v.wxyz;
    v ^= v >> 16;
    v += v.yzxy * v.wxyz;
    return vec4(v >> 8) / 16777216.0;
}

float contraction(float beats) {
    const float PUSH = 0.27, OPENING = 0.66;
    float phase = fract(beats);
    float x = phase < PUSH ? phase / PUSH : 1.0 - pow(clamp((phase - PUSH) / OPENING, 0.0, 1.0), 0.85);
    return x * x * (3.0 - 2.0 * x);
}

float smooth_contraction(float beats) { return 0.5 - 0.5 * cos(TAU * (beats + 0.21)); }

float glided(float beats) {
    const float SLOWEST = 0.30;
    float x = fract(beats);
    return floor(beats) + SLOWEST * x + (1.0 - SLOWEST) * x * x * (6.0 + x * (3.0 * x - 8.0));
}

Animal animal(int i) {
    Kind kind = KIND[i];
    float progress = iTime / LOOP_SECONDS * kind.passes + kind.start;
    int pass_ = int(progress) % int(kind.passes);
    float x = fract(progress);
    vec4 chance = random(i, pass_), chance2 = random(i + 40, pass_);

    Animal a;
    a.size = kind.size * mix(0.9, 1.1, chance2.w);
    a.clearness = kind.clearness;
    a.seed = float(i) + 10.0 * chance.w;
    a.beats = kind.beats_per_pass * (x + 0.010 * sin(TAU * (3.0 * x + chance.z)));

    float aspect = iResolution.x / iResolution.y;
    float lane = fract(kind.lane + 0.381966 * float(pass_)), angle = mix(-0.6, 0.6, chance.y);
    a.middle = vec2((2.0 * lane - 1.0) * 0.9 * aspect, 0.0);
    a.heading = vec2(sin(angle), cos(angle));
    float before = (1.0 + 1.2 * a.size) / a.heading.y, after = (1.0 + 0.4 * a.size) / a.heading.y + (0.7 + param_tentacles) * a.size * 1.1;
    a.stroke_length = (before + after) / a.size / kind.beats_per_pass;
    a.way = a.stroke_length * glided(a.beats) - before / a.size;
    a.bend = vec4(0.42, TAU * chance.x, 0.36, TAU * chance.z);
    a.lean = mix(-0.45, 0.45, chance2.x);
    return a;
}

vec3 path(Animal a, float way) {
    vec2 aside = vec2(a.heading.y, -a.heading.x);
    float swing = 1.25 * sin(a.bend.x * way + a.bend.y), depth = 1.2 * sin(a.bend.z * way + a.bend.w) + a.lean * way;
    return vec3(a.heading * way + aside * swing, depth);
}

mat3 frame(Animal a, float way) {
    vec2 aside = vec2(a.heading.y, -a.heading.x);
    float swing = 1.25 * a.bend.x * cos(a.bend.x * way + a.bend.y), depth = 1.2 * a.bend.z * cos(a.bend.z * way + a.bend.w) + a.lean;
    vec3 axis = normalize(vec3(a.heading + aside * swing, depth));
    vec3 side = normalize(cross(axis, vec3(0.0, 0.0, 1.0)));
    return mat3(side, axis, cross(side, axis));
}

vec3 in_the_wake(Animal a, vec3 p, float trailing) {
    vec3 rigid = path(a, a.way) + frame(a, a.way) * p;
    if (trailing <= 0.0) return rigid;
    float way = a.way + p.y;
    return mix(rigid, path(a, way) + frame(a, way) * vec3(p.x, 0.0, p.z), smoothstep(0.0, 1.6, trailing));
}

vec4 to_screen(Animal a, vec3 p) {
    vec2 screen = a.middle + a.size * p.xy;
    return vec4(screen.x * iResolution.y / iResolution.x, screen.y, 0.0, 1.0);
}

float slope_of_bell(float beats, float u) {
    float open = 1.38 * u + 0.30 * u * u * u - 0.22 * u * u * u * u * u * u;
    float lag = 0.13 * u * u;
    float closing = contraction(beats - lag);
    float drag = contraction(beats - lag - 0.07) - closing;
    return open + closing * (0.12 * u + 0.72 * u * u * u) + drag * 0.55 * smoothstep(0.70, 1.0, u);
}

struct Profile { float radius, height, slope; };

Profile bell_profile(float beats, float u) {
    const int STEPS = 14;
    float du = u / float(STEPS) * (1.0 - 0.07 * contraction(beats)), slope = 0.0;
    vec2 sum = vec2(0.0);
    for (int i = 0; i < STEPS; i++) {
        slope = slope_of_bell(beats, u * (float(i) + 0.5) / float(STEPS));
        sum += vec2(cos(slope), -sin(slope)) * du;
    }
    return Profile(sum.x, sum.y, slope_of_bell(beats, u));
}

vec3 warm_tint() { return mix(vec3(0.86, 0.68, 0.58), vec3(0.60, 0.42, 0.37), iLight); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float value_noise(vec2 p) {
    vec2 cell = floor(p), f = p - cell;
    f = f * f * (3.0 - 2.0 * f);
    return 0.5 + mix(mix(grain(cell), grain(cell + vec2(1.0, 0.0)), f.x), mix(grain(cell + vec2(0.0, 1.0)), grain(cell + vec2(1.0, 1.0)), f.x), f.y);
}
