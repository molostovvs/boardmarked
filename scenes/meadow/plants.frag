layout(location = 0) in vec4 light;
layout(location = 1) in vec4 shape;
layout(location = 2) in float along_head;
layout(location = 3) flat in ivec2 kind;
layout(location = 0) out vec4 color;

const int LEAF = 0, OAT = 1, TIMOTHY = 2, FESCUE = 3, UMBEL = 4;

float covered(float distance_outside) { return clamp(0.5 - distance_outside * shape.z, 0.0, 1.0); }

struct Panicle { vec2 grain_way; float pitch, grain_length, grain_half_width, branch_climb, pitches_down_to_the_lowest_grain; };
const Panicle OAT_PANICLE = Panicle(vec2(0.287348, -0.957826), 0.36, 0.30, 0.075, 0.42, 1.6), FESCUE_PANICLE = Panicle(vec2(0.287348, 0.957826), 0.40, 0.50, 0.125, 1.10, 4.9);

float spikelets(vec2 p, float length_in_widths, Panicle panicle) {
    const float FAR_AWAY = 1e6, WIDENING = 0.25;
    const int GRAINS_ON_A_SIDE = 3;
    float narrowing = 1.10 - 0.80 * p.y / length_in_widths, pixel = shape.w, reach = length_in_widths - max(panicle.grain_way.y, 0.0) * 2.5 * panicle.grain_length;
    int lowest = int(ceil(p.y / panicle.pitch - panicle.pitches_down_to_the_lowest_grain));
    lowest += (lowest ^ int(p.x < 0.0)) & 1;
    p.x = abs(p.x);
    vec3 nearest = vec3(FAR_AWAY);
    vec2 in_grain = vec2(0.0);
    for (int n = 0; n < GRAINS_ON_A_SIDE; n++) {
        int i = lowest + 2 * n;
        float luck = hash(ivec2(i, kind.y));
        vec2 center = vec2((0.22 + 0.58 * luck) * narrowing, (float(i) + 0.95 + 0.6 * luck) * panicle.pitch), d = p - center;
        vec2 q = vec2(abs(d.x * panicle.grain_way.y - d.y * panicle.grain_way.x), dot(d, panicle.grain_way) - panicle.grain_length);
        vec2 branch = vec2(center.x, panicle.branch_climb), beside = d + branch * clamp(-dot(d, branch) / dot(branch, branch), 0.0, 1.0);
        float awn = max(q.x * pixel - 0.35, (abs(q.y - panicle.grain_length) - 0.8 * panicle.grain_length) * pixel);
        vec3 grain_twig_awn = i >= 0 && center.y < reach ? vec3(q.x * q.x + q.y * q.y * WIDENING * WIDENING, dot(beside, beside), awn) : vec3(FAR_AWAY);
        in_grain = grain_twig_awn.x < nearest.x ? q : in_grain;
        nearest = min(nearest, grain_twig_awn);
    }
    float florets = 0.80 + 0.20 * cos(in_grain.y / panicle.grain_length * 14.0 + in_grain.x * 9.0);
    float grain = (sqrt(nearest.x) - panicle.grain_half_width) * pixel, line = min(sqrt(nearest.y) * pixel - 0.3, nearest.z);
    return max(florets * covered(grain), 0.6 * covered(line));
}

float umbel(vec2 p) {
    const float RAYS = 13.0, SPREAD = 1.15;
    float angle = atan(p.x, p.y + 0.12), radius = length(p + vec2(0.0, 0.12)), pixel = shape.w;
    float cell = floor(angle / (2.0 * SPREAD) * RAYS), center = (cell + 0.5) * 2.0 * SPREAD / RAYS;
    if (abs(center) > SPREAD) return 0.0;
    float luck = hash(ivec2(int(cell) + 50, kind.y)), tip = 0.66 + 0.10 * luck + 0.22 * abs(center);
    float ray = covered(abs(angle - center) * radius * pixel - 0.35) * step(radius, tip) * 0.7;
    vec2 d = vec2((angle - center) * radius, radius - tip) / vec2(0.105, 0.065);
    float florets = 0.72 + 0.28 * hash(ivec2(floor(p * 34.0)) + kind.y);
    return max(ray, florets * covered((length(d) - 1.0) * 0.08 * pixel));
}

void main() {
    float alpha = covered(abs(shape.x) - shape.y), lit = 1.0;
    if (kind.x == LEAF) lit = 0.92 + 0.16 * clamp(shape.w, 0.0, 1.0);
    else if (along_head > 0.0) {
        float length_in_widths = kind.x == OAT ? 5.5 : kind.x == TIMOTHY ? 12.0 : kind.x == FESCUE ? 10.0 : 0.74;
        vec2 p = vec2(shape.x / shape.w, along_head * length_in_widths);
        if (kind.x == OAT || kind.x == FESCUE) alpha = max(alpha * step(along_head, kind.x == OAT ? 0.9 : 0.95), spikelets(p, length_in_widths, kind.x == OAT ? OAT_PANICLE : FESCUE_PANICLE));
        if (kind.x == UMBEL) alpha = umbel(p);
        if (kind.x == TIMOTHY) alpha = covered(abs(shape.x) - shape.w * sqrt(clamp(1.0 - pow(abs(along_head * 2.0 - 1.0), 5.0), 0.0, 1.0)) * (0.85 + 0.15 * sin(along_head * 60.0)));
    }
    alpha *= light.a;
    color = vec4(light.rgb * lit * alpha, alpha);
}
