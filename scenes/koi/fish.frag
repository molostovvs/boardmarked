layout(location = 0) in vec4 place;
layout(location = 1) in float along_body;
layout(location = 2) flat in ivec2 part_and_fish;
layout(location = 3) flat in float depth;
layout(location = 4) in float leaning;
layout(location = 0) out vec4 color;

const vec3 PEARL = vec3(0.900, 0.875, 0.815), SUMI = vec3(0.060, 0.066, 0.075), EARTH = vec3(0.42, 0.34, 0.29);
const vec3 LIGHT_FROM = vec3(-0.36, 0.48, 0.80);
const float RING_BENDS_PIXELS = 9.0;
const float SNOUT = 0.052, SNOUT_BLUNTNESS = 2.4;
const int KOHAKU = 0, PLAIN = 1, TANCHO = 2, SANKE = 3;

float tapered(float q) { return smoothstep(0.0, 0.10, q) * smoothstep(1.0, 0.75, q); }

struct Spot { int part; int fish; float s; float q; float across; float v; float round_v; float edge; float pixel; float depth; float pool; vec2 leftwards; };

float soft_fbm(vec2 p) { return 0.66 * noise(p) + 0.34 * noise(p * 2.3 + 17.0); }

float fbm(vec2 p) { return 0.52 * noise(p) + 0.28 * noise(p * 2.1 + 17.0) + 0.13 * noise(p * 4.3 + 41.0) + 0.07 * noise(p * 9.1 + 73.0); }

float seed(Spot a, int what) { return 40.0 * hash(ivec2(a.fish, what)); }

int kind(int fish) { return int[](KOHAKU, PLAIN, KOHAKU, TANCHO, KOHAKU, SANKE, PLAIN)[fish % 7]; }

float red_at(Spot a, float softness, float frayed) {
    int k = kind(a.fish);
    if (k == PLAIN) return 0.0;
    vec2 p = vec2(a.s * 9.0 + seed(a, 701), a.v * 1.25 + 1.7 * seed(a, 701));
    float field = soft_fbm(p) + frayed * (noise(p * 7.0) - 0.5);
    if (k == TANCHO) return smoothstep(0.2 * softness, -0.2 * softness, length(vec2(a.s - 0.115, a.v * 0.070)) - 0.044 + 0.05 * (field - 0.5));
    float body_only = smoothstep(0.02, 0.07, a.s) * smoothstep(0.80, 0.72, a.s);
    return smoothstep(-softness, softness, field - 0.49) * body_only;
}

float black_at(Spot a, float softness) {
    if (kind(a.fish) != SANKE) return 0.0;
    float field = fbm(vec2(a.s * 15.0 + seed(a, 703), a.v * 2.0 + seed(a, 703)));
    return smoothstep(-softness, softness, field - 0.62) * smoothstep(0.1, 0.2, a.s);
}

vec2 scale_cell(Spot a) { return vec2(a.s * 44.0, asin(clamp(a.v, -1.0, 1.0)) * 4.2); }

float scale_rims(Spot a) {
    vec2 cell = scale_cell(a);
    float row = floor(cell.x);
    vec2 p = vec2(fract(cell.x), fract(cell.y + 0.5 * mod(row, 2.0)) - 0.5);
    float rim = length(vec2(p.x - 0.10, p.y * 1.3));
    return smoothstep(0.45, 0.85, rim) * smoothstep(0.20, 0.28, a.s) * smoothstep(0.80, 0.70, a.s);
}

float scale_shine(Spot a) {
    vec2 cell = scale_cell(a);
    float row = floor(cell.x);
    return (hash(ivec2(int(row), int(floor(cell.y + 0.5 * mod(row, 2.0))) + 50)) - 0.5) * smoothstep(0.20, 0.30, a.s) * smoothstep(0.80, 0.70, a.s);
}

float eye_distance(Spot a) { return length(vec2((a.s - 0.078) / 0.011, (abs(a.v) - 0.88) / 0.12)); }

vec4 body_in_water(Spot a, float detail) {
    float dome = sqrt(max(1.0 - a.round_v * a.round_v, 0.0));
    float muscle = fbm(vec2(a.s * 14.0, a.v * 2.0) + seed(a, 705));
    vec3 tint = PEARL * (0.90 + 0.20 * muscle);
    tint = mix(tint, param_color * (0.82 + 0.36 * muscle), 0.94 * red_at(a, 0.035, 0.10));
    tint = mix(tint, SUMI, 0.90 * black_at(a, 0.03));
    float head = smoothstep(0.215, 0.175, a.s + 0.035 * a.v * a.v);
    vec3 normal = normalize(vec3(a.leftwards * a.v, dome + 0.12));
    float facing = max(dot(normal, normalize(LIGHT_FROM)), 0.0);
    float rims = detail * scale_rims(a);
    float light = 0.05 + 1.04 * facing;
    light *= (1.0 - 0.22 * rims * (0.4 + 0.6 * dome)) * (1.0 + 0.16 * detail * scale_shine(a));
    light *= 1.0 - 0.20 * detail * smoothstep(0.013, 0.0, abs(a.s - 0.192 + 0.035 * a.v * a.v)) * smoothstep(0.1, 0.7, abs(a.v));
    light *= 1.0 - 0.10 * detail * head * smoothstep(0.35, 0.0, abs(abs(a.v) - 0.45)) * smoothstep(0.03, 0.1, a.s);
    light *= 1.0 - 0.28 * smoothstep(0.12, 0.0, abs(a.v)) * smoothstep(0.32, 0.38, a.s) * smoothstep(0.76, 0.66, a.s);
    light *= 1.0 - 0.80 * smoothstep(1.2, 0.6, eye_distance(a));
    float wet = pow(max(dot(reflect(vec3(0.0, 0.0, -1.0), normal), normalize(LIGHT_FROM)), 0.0), 14.0);
    vec3 shine = vec3(0.90, 0.96, 1.0) * wet * 0.16 * detail * (1.0 - 0.7 * rims);
    return vec4(tint * light + shine, smoothstep(0.83, 0.79, a.s));
}

float hairs(float v, float key) { return 0.62 * noise(vec2(v * 7.0, key)) + 0.38 * noise(vec2(v * 17.0, key + 9.0)); }

bool is_tail(Spot a) { return a.part == LOWER_TAIL || a.part == UPPER_TAIL; }

float fin_tip(Spot a) {
    float fringe = hairs(a.v, float(3 * a.fish + a.part)) - 0.5;
    if (!is_tail(a)) return 0.93 - 0.20 * (a.v - 0.25) * (a.v - 0.25) + 0.16 * fringe;
    float outer = a.part == UPPER_TAIL ? a.v : -a.v;
    return 0.60 + 0.34 * smoothstep(-0.9, 0.7, outer) + 0.18 * fringe;
}

vec4 fin_in_water(Spot a, float detail) {
    float tip = fin_tip(a);
    float bent_v = a.v + 0.05 * sin(5.0 * a.q + float(a.fish));
    float ray = hairs(bent_v, 5.0 + float(a.part));
    float cover = smoothstep(tip, tip - 0.14, a.q) * smoothstep(1.0, 0.80, abs(a.v));
    float thin = mix(0.90, 0.40, smoothstep(0.0, 0.75, a.q)) * mix(1.0, 0.45 + 1.0 * ray, detail * smoothstep(0.0, 0.3, a.q));
    vec3 tint = PEARL * mix(0.80, 0.66, a.q) * mix(1.0, 0.75 + 0.45 * ray, detail);
    return vec4(tint, clamp(cover * thin, 0.0, 1.0));
}

vec4 dorsal_in_water(Spot a, float detail) {
    float outward = a.v * clamp(20.0 * leaning, -1.0, 1.0);
    float ray = noise(vec2((a.q - 0.22 * outward) * 24.0, 3.0));
    float free_edge = smoothstep(1.0, 0.6, outward);
    return vec4(PEARL * mix(0.62, 0.62 + 0.30 * ray, detail), tapered(a.q) * free_edge * mix(0.62, 0.35 + 0.45 * ray, detail));
}

vec4 in_water(Spot a) {
    float detail = exp(-1.6 * a.depth);
    vec4 look = vec4(PEARL * 0.62, 0.8 * tapered(a.q));
    if (a.part == BODY) look = body_in_water(a, detail);
    else if (a.part < BODY) look = fin_in_water(a, detail);
    else if (a.part == DORSAL) look = dorsal_in_water(a, detail);
    float softness = (0.9 + 6.0 * a.depth) * a.pixel;
    float cover = look.a * smoothstep(-softness, softness, a.edge);
    float seen = exp(-2.05 * a.depth / param_clearness);
    vec3 filtered = look.rgb * mix(vec3(0.60, 0.84, 0.86), vec3(1.0), seen) * (0.70 + 0.65 * a.pool);
    return vec4(mix(mix(DEEP_WATER, HIGH_WATER, 0.6), filtered, 0.95 * seen), 1.0) * cover;
}

float stroke_hairs(Spot a) { return 0.6 * noise(vec2(a.s * 5.0, a.across * 85.0 + seed(a, 711))) + 0.4 * noise(vec2(a.s * 7.0, a.across * 170.0 + seed(a, 712))); }

float body_ink(Spot a, float hair) {
    float loaded_side = hash(ivec2(a.fish, 713)) < 0.5 ? -1.0 : 1.0;
    float across = 0.5 + 0.5 * a.v * loaded_side;
    float wash = fbm(vec2(a.s * 7.0, a.v * 1.2) + seed(a, 714));
    bool dark_carp = kind(a.fish) == PLAIN;
    float ink = dark_carp ? mix(0.10, 0.62, smoothstep(0.05, 0.85, across + 0.5 * (wash - 0.5))) : mix(0.02, 0.24, smoothstep(0.45, 1.0, across + 0.4 * (wash - 0.5)));
    float head = smoothstep(0.235, 0.185, a.s + 0.05 * a.v * a.v + 0.05 * (hair - 0.5));
    ink = mix(ink, dark_carp ? 1.02 - 0.55 * wash + 0.25 * smoothstep(0.75, 1.0, a.round_v) : 0.14 + 0.20 * wash * across, head);
    float root = smoothstep(0.50, 0.72, a.s + 0.05 * (hair - 0.5));
    ink = mix(ink, dark_carp ? 0.88 : 0.46, root);
    ink *= mix(1.0, smoothstep(0.30, 0.52, hair), smoothstep(0.66, 0.80, a.s));
    float outline = smoothstep(0.016, 0.004, a.edge) * smoothstep(0.30, 0.60, 0.5 * smoothstep(0.05, 0.01, a.s) + noise(vec2(a.s * 9.0, a.v < 0.0 ? 3.0 : 8.0) + seed(a, 715)));
    ink = max(ink, outline * (dark_carp ? 0.55 : 0.62));
    return ink;
}

vec4 on_paper(Spot a, vec3 sheet) {
    float hair = stroke_hairs(a);
    float ragged = 0.006 * (soft_fbm(vec2(a.s * 31.0, a.v < 0.0 ? 1.0 : 5.0) + seed(a, 716)) - 0.6);
    float softness = (1.0 + 2.5 * a.depth) * a.pixel;
    float shape = smoothstep(-softness, softness, a.edge + (a.part >= DORSAL ? 0.0 : ragged));
    float diluted = exp(-1.05 * a.depth / param_clearness);
    float grain = 0.93 + 0.14 * noise(vec2(a.s, a.across) * 170.0);
    if (a.part == BODY) {
        float ink = body_ink(a, hair);
        float red = red_at(a, 0.07, 0.05), rim = red * (1.0 - red) * 4.0;
        float eye = eye_distance(a);
        ink = mix(ink, 0.95, smoothstep(1.1, 0.8, eye));
        ink = max(ink * (1.0 - 0.75 * red), 0.90 * black_at(a, 0.09));
        vec3 pigment = mix(param_color, EARTH, 0.45 * min(a.depth, 1.0)) * (1.0 - 0.12 * rim);
        float wash = fbm(vec2(a.s * 11.0, a.v * 1.7) + seed(a, 717));
        vec3 painted = mix(sheet, pigment, red * (0.50 + 0.55 * wash) * diluted * grain);
        painted = mix(painted, INK, clamp(ink * diluted * grain, 0.0, 1.0));
        return vec4(painted, 1.0) * shape * smoothstep(0.83, 0.80, a.s);
    }
    if (a.part >= DORSAL) return vec4(INK, 1.0) * 0.88 * diluted * shape * tapered(a.q);
    float key = float(3 * a.fish + a.part);
    float ray = hairs(a.v + 0.05 * sin(5.0 * a.q + key), key);
    float dry = smoothstep(0.0, 0.06, a.q) * smoothstep(-0.02, 0.10, fin_tip(a) - a.q - 0.35 * smoothstep(0.45, 1.0, a.q) * ray);
    float amount = mix(0.80, 0.30, smoothstep(0.0, 0.55, a.q)) * (0.62 + 0.75 * ray);
    amount *= dry * smoothstep(1.0, 0.86, abs(a.v)) * shape * diluted * grain * (kind(a.fish) == PLAIN ? 1.0 : 0.72);
    return vec4(INK, 1.0) * clamp(amount, 0.0, 1.0);
}

void main() {
    vec2 screen = vec2(gl_FragCoord.x, iResolution.y - gl_FragCoord.y);
    vec2 bent = texture(iChannel0, screen / iResolution.xy).xy * RING_BENDS_PIXELS * iResolution.y / 1440.0 * smoothstep(0.0, 0.35, depth);
    vec4 here = place + dFdx(place) * bent.x - dFdy(place) * bent.y;
    Spot a;
    a.part = part_and_fish.x;
    a.fish = part_and_fish.y;
    a.s = along_body + dFdx(along_body) * bent.x - dFdy(along_body) * bent.y;
    a.q = here.x;
    float half_width = max(here.z, 0.0001);
    a.across = here.y;
    a.v = here.y / half_width;
    a.round_v = abs(a.v);
    if (a.part == BODY) a.round_v = pow(pow(a.round_v, SNOUT_BLUNTNESS) + pow(max(1.0 - a.s / SNOUT, 0.0), SNOUT_BLUNTNESS), 1.0 / SNOUT_BLUNTNESS);
    a.edge = (1.0 - a.round_v) * half_width;
    a.pixel = here.w;
    a.depth = depth;
    a.pool = light_pool((2.0 * screen - iResolution.xy) / iResolution.y);
    a.leftwards = normalize(vec2(dFdx(place.y), -dFdy(place.y)) + 0.000001);
    color = vec4(0.0);
    if (iLight < 1.0) color += (1.0 - iLight) * in_water(a);
    if (iLight > 0.0) color += iLight * on_paper(a, paper(screen * 1440.0 / iResolution.y));
}
