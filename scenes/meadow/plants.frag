layout(location = 0) in vec3 light;
layout(location = 1) in vec4 shape;
layout(location = 2) in vec2 head;
layout(location = 3) flat in ivec2 kind;
layout(location = 0) out vec4 color;

const int LEAF = 0, OAT = 1, TIMOTHY = 2, FESCUE = 3, UMBEL = 4;
const float HEAD_ASPECT[5] = float[](1.0, 5.5, 12.0, 10.0, 0.74);

float covered(float distance_outside) { return clamp(0.5 - distance_outside / (1.0 + 2.0 * shape.w), 0.0, 1.0); }

struct Panicle { float pitch; vec2 grain_way; float grain_length; float grain_half_width; float branch_climb; };
const Panicle OAT_PANICLE = Panicle(0.36, vec2(0.30, -1.0), 0.30, 0.075, 0.42), FESCUE_PANICLE = Panicle(0.40, vec2(0.30, 1.0), 0.50, 0.125, 1.10);

float spikelets(vec2 p, float length_in_widths, Panicle panicle) {
    float inside = 0.0, narrowing = 1.10 - 0.80 * p.y / length_in_widths, pixel = head.y;
    int middle = int(floor(p.y / panicle.pitch));
    for (int i = middle - 4; i <= middle + 2; i++) {
        float luck = hash(ivec2(i, kind.y)), side = (i & 1) == 0 ? 1.0 : -1.0;
        vec2 center = vec2(side * (0.22 + 0.58 * luck) * narrowing, (float(i) + 0.95 + 0.6 * luck) * panicle.pitch);
        vec2 axis = normalize(panicle.grain_way * vec2(side, 1.0)), d = p - center - axis * panicle.grain_length;
        vec2 q = vec2(dot(d, vec2(axis.y, -axis.x)), dot(d, axis));
        float awn = max(abs(q.x) * pixel - 0.35, (abs(q.y - panicle.grain_length) - 0.8 * panicle.grain_length) * pixel);
        float florets = 0.80 + 0.20 * cos(q.y / panicle.grain_length * 14.0 + abs(q.x) * 9.0);
        float outside = (length(q * vec2(1.0, panicle.grain_half_width / panicle.grain_length)) - panicle.grain_half_width) * pixel;
        vec2 foot = vec2(0.0, center.y - panicle.branch_climb), branch = center - foot;
        float t = clamp(dot(p - foot, branch) / dot(branch, branch), 0.0, 1.0);
        float twig = length(p - foot - branch * t) * pixel - 0.3;
        bool grows = i >= 0 && center.y + max(axis.y, 0.0) * 2.5 * panicle.grain_length < length_in_widths;
        if (grows) inside = max(inside, max(florets * covered(outside), 0.6 * max(covered(twig), covered(awn))));
    }
    return inside;
}

float umbel(vec2 p) {
    const float RAYS = 13.0, SPREAD = 1.15;
    float angle = atan(p.x, p.y + 0.12), radius = length(p + vec2(0.0, 0.12)), pixel = head.y;
    float cell = floor(angle / (2.0 * SPREAD) * RAYS), center = (cell + 0.5) * 2.0 * SPREAD / RAYS;
    if (abs(center) > SPREAD) return 0.0;
    float luck = hash(ivec2(int(cell) + 50, kind.y)), tip = 0.66 + 0.10 * luck + 0.22 * abs(center);
    float ray = covered(abs(angle - center) * radius * pixel - 0.35) * step(radius, tip) * 0.7;
    vec2 d = vec2((angle - center) * radius, radius - tip) / vec2(0.105, 0.065);
    float florets = 0.72 + 0.28 * hash(ivec2(floor(p * 34.0)) + kind.y);
    return max(ray, florets * covered((length(d) - 1.0) * 0.08 * pixel));
}

void main() {
    float alpha = covered(abs(shape.x) - shape.y);
    if (kind.x != LEAF && head.x > 0.0) {
        float length_in_widths = HEAD_ASPECT[kind.x];
        vec2 p = vec2(shape.x / head.y, head.x * length_in_widths);
        if (kind.x == OAT) alpha = max(alpha * step(head.x, 0.9), spikelets(p, length_in_widths, OAT_PANICLE));
        if (kind.x == FESCUE) alpha = max(alpha * step(head.x, 0.95), spikelets(p, length_in_widths, FESCUE_PANICLE));
        if (kind.x == UMBEL) alpha = umbel(p);
        if (kind.x == TIMOTHY) alpha = covered(abs(shape.x) - head.y * sqrt(clamp(1.0 - pow(abs(head.x * 2.0 - 1.0), 5.0), 0.0, 1.0)) * (0.85 + 0.15 * sin(head.x * 60.0)));
    }
    alpha *= shape.z;
    vec3 shaded = light * (kind.x == LEAF ? 0.92 + 0.16 * smoothstep(-0.12, 0.12, shape.x / max(shape.y, 1.0)) : 1.0);
    color = vec4(shaded * alpha, alpha);
}
