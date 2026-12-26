struct Tree { vec2 foot; float height; float crown_foot; float spread; int seed; };
struct Bough { vec3 root; vec2 way; float reach; float up; };

Bough bough_of(Tree tree, int number, int boughs) {
    int half_of_them = boughs / 2;
    bool in_front = number >= half_of_them;
    vec4 chance = random(uvec2(tree.seed, number + 1000));
    float up = (float(number % half_of_them) + chance.x) / float(half_of_them);
    float turn = (in_front ? -1.0 : 1.0) * (0.02 + 0.96 * chance.y) * 0.5 * TAU;
    Bough bough;
    bough.up = up;
    bough.way = vec2(cos(turn), sin(turn));
    float cone = pow(1.0 - up, 0.82) * smoothstep(-0.18, 0.12, up) + 0.010;
    float gaps = smooth_noise(vec2(turn * 1.3 + float(tree.seed), up * 9.0));
    bough.reach = tree.height * tree.spread * cone * (0.45 + 0.40 * chance.z + 0.45 * gaps);
    bough.root = vec3(tree.foot.x, tree.height * mix(tree.crown_foot, 0.975, up), tree.foot.y);
    return bough;
}

vec3 on_bough(Bough bough, float along, float across) {
    float rises = mix(-0.22, 0.85, bough.up * bough.up), sags = mix(0.52, 0.42, bough.up);
    float fan = 0.27 * bough.reach * sin(0.5 * TAU * pow(along, 0.75));
    vec2 ground = bough.way * along * bough.reach + vec2(-bough.way.y, bough.way.x) * across * fan;
    float height = bough.reach * (rises * along - sags * along * along + 0.16 * along * along * along) - 0.42 * abs(across) * fan;
    return bough.root + vec3(ground.x, height, ground.y);
}
