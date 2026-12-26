const float GOLDEN_ANGLE = 2.3999632;

float further_from_the_window(float x) { return 1.0 + 0.50 * x / aspect(); }

vec2 on_sun(int i, int samples) {
    return sqrt((float(i) + 0.5) / float(samples)) * direction(float(i) * GOLDEN_ANGLE);
}
