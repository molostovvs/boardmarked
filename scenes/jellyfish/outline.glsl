float cover_at_outline(float facing) {
    float pixels_to_outline = 0.5 * abs(facing) / max(fwidth(facing), 1e-6);
    return smoothstep(0.0, 2.2, pixels_to_outline);
}
