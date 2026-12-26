struct Moon { vec2 place; float radius; };
const Moon FAR_MOONS[2] = Moon[](Moon(vec2(-1.28, 0.70), 0.030), Moon(vec2(-0.46, 0.585), 0.0085));

vec4 far_moon(Moon moon, vec2 p, vec2 pixel) {
    vec2 d = (p - moon.place - vec2(0.05 * sin(loop_angle() + 9.0 * moon.radius), 0.0)) / moon.radius;
    float pixels = moon.radius * 0.5 * iResolution.y, distance_ = length(d);
    float inside = clamp((1.0 - distance_) * pixels + 0.5, 0.0, 1.0);
    if (distance_ > 1.5) return vec4(0.0);
    vec3 normal = vec3(d, sqrt(max(1.0 - distance_ * distance_, 0.0)));
    float seas = noise(d * 2.3 + 5.0, 64) * 0.6 + noise(d * 6.0 + 9.0, 64) * 0.4;
    float day = smoothstep(-0.05, 0.9, dot(normal, normalize(vec3(0.93, 0.25, 0.10))));
    vec3 dark = NIGHT + param_color * (0.010 + 0.62 * day * (0.65 + 0.6 * seas)) * param_brightness;
    float edge = clamp(1.4 - abs(1.0 - distance_) * pixels, 0.0, 1.0), shade = hatched(pixel, 5.0 * iResolution.y / 1440.0, 0.55 * smoothstep(0.35, 0.0, day));
    vec3 light = mix(PAPER, param_color, 0.62 * max(edge, shade));
    return mix(vec4(dark, 1.0) * inside, vec4(light, 1.0) * max(inside, edge), iLight);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec3 color = texelFetch(iChannel0, ivec2(fragCoord), 0).rgb;
    for (int i = 0; i < 2; i++) {
        vec4 moon = far_moon(FAR_MOONS[i], p, fragCoord);
        color = moon.rgb + moon.a * grain(fragCoord) * 1.5 / 255.0 + color * (1.0 - moon.a);
    }
    fragColor = vec4(color, 1.0);
}
