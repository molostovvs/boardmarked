#include "stroke.glsl"

const int TREES_PER_PASS = 6;
const Stand STAND = Stand(12, 150, 84, 58, 0.50, 0.050, 0.25);
const vec4 NEAR[12] = vec4[](
    vec4(-0.93, 34.0, 20.0, 0.155), vec4(1.42, 33.0, 22.0, 0.150), vec4(-1.30, 29.0, 23.0, 0.150), vec4(1.75, 27.0, 20.0, 0.165),
    vec4(-0.62, 28.0, 7.0, 0.19), vec4(1.24, 25.0, 5.0, 0.21), vec4(-1.72, 22.0, 24.0, 0.150), vec4(2.06, 20.0, 23.0, 0.150),
    vec4(-1.36, 19.0, 4.6, 0.22), vec4(1.72, 17.5, 3.4, 0.24), vec4(-2.18, 15.0, 25.0, 0.140), vec4(2.42, 14.0, 24.0, 0.145));

void draw_near_trees(int first_tree) {
    int strokes_of_tree = STAND.boughs * (STAND.twigs + STAND.snow), tree = stroke / strokes_of_tree + first_tree;
    if (forest_stands() || tree >= first_tree + TREES_PER_PASS) { leave_out(); return; }
    vec4 n = NEAR[tree];
    float screen_x = sign(n.x) * max(abs(n.x) + (aspect() - 2.389), 0.35 * abs(n.x));
    Tree standing = Tree(vec2(screen_x * n.y / FOCAL_LENGTH, n.y), n.z, n.z > 10.0 ? 0.035 + 0.07 * hash(ivec2(tree, 3)) : 0.015, n.w, 5000 + tree);
    draw_stroke(STAND, standing, stroke % strokes_of_tree);
}
