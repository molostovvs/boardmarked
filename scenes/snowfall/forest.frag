const vec3 PAPER = vec3(0.945, 0.950, 0.952);

float ground_line(float x) { return HORIZON - 0.004 + 0.018 * smooth_noise(vec2(x * 0.6 + 4.0, 2.0)); }

vec3 air(vec2 p) {
    float t = loop_angle(), up = p.y - HORIZON;
    float banks = 0.6 * smooth_noise(vec2(p.x * 0.5 + 0.8 * sin(3.0 * t), p.y * 1.3 + 0.4 * cos(4.0 * t)) + 30.0)
        + 0.4 * smooth_noise(vec2(p.x * 1.3 - 0.7 * sin(5.0 * t), p.y * 2.9 + 0.3 * sin(6.0 * t)) + 70.0);
    float glow = exp(-1.35 * max(up, 0.0)) * (0.72 + 0.28 * exp(-pow((p.x - CLEARING) / 1.3, 2.0)));
    vec3 night = param_color * mix(0.150, 0.405, glow) * (0.82 + 0.36 * banks);
    vec3 day = mix(PAPER, mix(PAPER, param_color, 0.16), clamp(0.15 + 0.35 * up, 0.0, 0.7) * (0.4 + 0.9 * banks));
    return mix(night, day, iLight);
}

vec3 ground(vec2 p, vec3 behind) {
    float depth = max(ground_line(p.x) - p.y, 0.0), distance = min(FOCAL_LENGTH * EYE_HEIGHT / (depth + 0.012), 220.0);
    vec2 place = vec2(p.x * distance / FOCAL_LENGTH, distance);
    float slope = smooth_noise(place * vec2(0.30, 0.42)) * 0.6 + smooth_noise(place * vec2(0.9, 1.5) + 9.0) * 0.4;
    float shade = 0.80 + 0.34 * slope;
    float clearing = 0.80 + 0.20 * exp(-pow((p.x - CLEARING) / 1.5, 2.0));
    vec3 night = param_color * vec3(0.94, 1.0, 1.05) * 0.47 * shade * clearing * mix(1.0, 0.62, smoothstep(0.1, 0.55, depth));
    vec3 day = mix(vec3(0.985), param_color, 0.03 + 0.20 * (1.0 - slope) * smoothstep(0.0, 0.25, depth));
    return mix(behind, mix(night, day, iLight), 1.0 - exp(-depth / 0.05));
}

vec3 hut(vec3 behind, vec2 p) {
    vec2 d = p - WINDOW - vec2(0.0085, 0.0);
    float pixel = 2.0 / iResolution.y, slope = 0.0190 - 0.42 * abs(d.x);
    float wall = smoothstep(pixel, -pixel, max(abs(d.x) - 0.0190, d.y - slope)) * smoothstep(-0.020, -0.012, d.y);
    float roof = smoothstep(pixel, -pixel, max(abs(d.y - slope - 0.002) - 0.0028, abs(d.x) - 0.0235));
    vec3 logs = mix(param_color * 0.20, mix(PAPER, param_color, 0.55), iLight), snow = mix(param_color * 0.47, vec3(0.99), iLight);
    return mix(mix(behind, logs, wall * 0.85), snow, roof);
}

vec3 window_light(vec2 p) {
    vec2 d = p - WINDOW;
    float pixel = 2.0 / iResolution.y;
    vec2 pane = smoothstep(vec2(pixel), vec2(-pixel), abs(d) - vec2(0.0034, 0.0042));
    float bars = smoothstep(0.0, pixel, abs(d.x) - 0.0003) * smoothstep(0.0, pixel, abs(d.y - 0.001) - 0.0002);
    float r2 = dot(d, d);
    float halo = 0.00012 / (r2 + 0.00030) + 0.0010 / (r2 + 0.012);
    vec2 pool = (d - vec2(0.0, -0.035)) / vec2(0.055, 0.016);
    return param_window * (0.95 * pane.x * pane.y * (0.4 + 0.6 * bars) + 0.45 * halo + 0.16 * exp(-dot(pool, pool)));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec4 trees = texelFetch(iChannel0, ivec2(fragCoord), 0);
    vec3 mist = air(p), behind = mist;
    if (p.y < HORIZON + 0.02) behind = ground(p, mist);
    vec3 needles = mix(param_color * vec3(0.060, 0.072, 0.080), param_color * 0.86, iLight);
    vec3 snow = mix(param_color * 0.66, vec3(0.995), iLight);
    vec3 color = behind * (1.0 - trees.a) + mist * trees.b + needles * trees.r + snow * trees.g;
    if (abs(p.x - WINDOW.x) < 0.05 && abs(p.y - WINDOW.y) < 0.05) color = hut(color, p);
    if (iLight < 1.0) color += (1.0 - iLight) * window_light(p);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
