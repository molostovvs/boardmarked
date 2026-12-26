#include "stroke.glsl"

const Stand STAND = Stand(230, 40, 8, 5, 1.30, 0.26, 0.85);

void main() {
    int strokes_of_tree = STAND.boughs * (STAND.twigs + STAND.snow), tree = stroke / strokes_of_tree;
    if (forest_stands() || tree >= STAND.trees) { leave_out(); return; }
    vec4 chance = random(uvec2(tree, 71));
    float distance = mix(170.0, 82.0, (float(tree) + chance.x) / float(STAND.trees));
    float screen_x = (fract(float(tree) * 0.618034 + 0.2 * chance.y) * 2.0 - 1.0) * (aspect() + 0.1);
    float height = mix(14.0, 27.0, chance.z) * (0.75 + 0.5 * smooth_noise(vec2(screen_x * 1.7 + 20.0, 3.0)));
    Tree standing = Tree(vec2(screen_x * distance / FOCAL_LENGTH, distance), height, 0.05, mix(0.12, 0.17, chance.w), 9000 + tree);
    draw_stroke(STAND, standing, stroke % strokes_of_tree);
}
