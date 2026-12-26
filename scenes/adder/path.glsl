struct Path { vec2 place; vec2 tangent; float slant; };

Path path_between(float from, float to, int level, float along) {
    float top = y_of_level(level), bottom = y_of_level(level + 1);
    float eased = along * along * along * (along * (along * 6.0 - 15.0) + 10.0);
    const float STEEPEST_SLOPE = 1.875;
    float slant = 16.0 * along * along * (1.0 - along) * (1.0 - along);
    return Path(vec2(mix(from, to, eased), mix(top, bottom, along)), normalize(vec2((to - from) * STEEPEST_SLOPE * slant, bottom - top)),
        from == to ? 0.0 : slant);
}

const int PIECES = 36;

float place_along_of_vertex(int vertex) {
    float even = float(vertex >> 1) / float(PIECES);
    float denser_in_the_bends = even * even * (3.0 - 2.0 * even);
    return mix(even, denser_in_the_bends, 0.75);
}
