#include "stroke.glsl"

const Stand STAND = Stand(85, 75, 16, 11, 0.80, 0.130, 0.46);

void main() {
    int strokes_of_tree = STAND.boughs * (STAND.twigs + STAND.snow), tree = stroke / strokes_of_tree;
    if (forest_stands() || tree >= STAND.trees) { leave_out(); return; }
    vec4 chance = random(uvec2(tree, 61)), more = random(uvec2(tree, 62));
    float distance = mix(78.0, 34.0, (float(tree) + chance.x) / float(STAND.trees));
    float screen_x = (fract(float(tree) * 0.618034 + 0.13 * chance.y) * 2.0 - 1.0) * (aspect() + 0.15);
    float from_clearing = screen_x - CLEARING, clearing = exp(-abs(from_clearing) / 0.5);
    screen_x += sign(from_clearing) * 0.30 * clearing;
    float bare = step(0.72, more.x);
    float height = mix(13.0, 25.0, chance.z) * (1.0 - 0.35 * clearing) * mix(1.0, 0.3, step(0.86, more.y));
    Tree standing = Tree(vec2(screen_x * distance / FOCAL_LENGTH, distance), height, mix(0.06, 0.42, bare), mix(0.13, 0.18, chance.w) * mix(1.0, 0.75, bare), 7000 + tree);
    draw_stroke(STAND, standing, stroke % strokes_of_tree);
}
