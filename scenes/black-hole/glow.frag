float cloud_layer(vec2 p, float detail, int seed) {
    const float TALLEST = 8.0;
    return noise(p.x * detail, 0.5 + p.y / TALLEST, int(TALLEST * detail), seed);
}

float clouds(vec2 p) {
    p = mat2(0.8, 0.6, -0.6, 0.8) * p + 0.4 * vec2(cos(loop_angle()), sin(loop_angle()));
    p += 0.35 * vec2(cloud_layer(p, 1.0, 5000), cloud_layer(p, 1.0, 5001));
    return smoothstep(-0.7, 0.9, cloud_layer(p, 1.25, 5002) + 0.5 * cloud_layer(p, 3.0, 5003) + 0.3 * cloud_layer(p, 7.0, 5004));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    View v = view_through(plane_from_screen(p), disk_axis());
    float light = 0.0;
    for (int order = 0; order < 2; order++) {
        Crossing c = crossing(v, order, iChannel0);
        if (c.radius < OUTER_EDGE) light += smooth_amount(c.radius) * heat(c);
    }
    fragColor = vec4(light, clouds(p), 0.0, 1.0);
}
