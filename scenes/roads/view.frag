const float WIDTH_OF_FRONT = 0.055, LIGHT_AHEAD_OF_FRONT = 0.013;
const vec3 HAZE = vec3(0.105, 0.135, 0.180);

struct Surface { float moonlight, sky, land, off_shore, height; };

float light_of_front(vec2 place) {
    float away = distance_from_root(iChannel1, place, root_now()), age = front() - away;
    float can_be_reached = smoothstep(1.06, 1.02, away);
    return can_be_reached * exp(-abs(age) / (age > 0.0 ? WIDTH_OF_FRONT : LIGHT_AHEAD_OF_FRONT));
}

vec3 night(Surface s, vec2 p, float distance_, float front_light, vec3 lamps) {
    float open = s.sky * s.sky, snow = smoothstep(0.24, 0.40, s.height), far = smoothstep(1.2, 4.2, distance_);
    vec3 ground = mix(vec3(0.012, 0.018, 0.030), vec3(0.050, 0.066, 0.092), open);
    ground += param_relief * mix(vec3(0.215, 0.275, 0.355), vec3(0.44, 0.48, 0.55), snow) * pow(s.moonlight, 1.3);
    float glint = exp(-1.5 * length((p - vec2(-0.75, 1.0)) / vec2(0.8, 0.9)));
    vec3 sea = vec3(0.010, 0.020, 0.034) + vec3(0.30, 0.36, 0.41) * glint * (0.7 + 0.6 * s.sky) + vec3(0.040, 0.058, 0.070) * exp(-14.0 * s.off_shore);
    vec3 color = mix(mix(sea, ground, s.land), HAZE, 0.45 * far * far);
    color += 0.17 * lamps * mix(0.25, 0.35 + 0.9 * s.moonlight + 0.5 * s.sky, s.land);
    return color + param_color * vec3(0.54, 0.42, 0.295) * front_light * mix(0.04, 0.10 + 0.60 * s.moonlight + 0.22 * open, s.land);
}

vec3 day(Surface s, float front_light) {
    float light = clamp(0.62 + param_relief * (1.15 * (s.moonlight - MOON.z) + 0.70 * (s.sky - 0.80)), -0.4, 1.0);
    vec3 paper = mix(vec3(0.905, 0.925, 0.860), vec3(0.975, 0.960, 0.925), smoothstep(0.02, 0.20, s.height));
    vec3 ground = paper * mix(vec3(0.770, 0.805, 0.835), vec3(1.0), light);
    vec3 sea = mix(vec3(0.735, 0.825, 0.850), vec3(0.835, 0.885, 0.895), smoothstep(0.0, 0.7, s.off_shore));
    vec3 color = mix(sea, ground, s.land);
    return color * mix(vec3(1.0), vec3(1.03, 0.90, 0.66), 0.80 * front_light * mix(0.15, 1.0, s.land));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y, uv = fragCoord / iResolution.xy;
    vec4 seen = texture(iChannel0, uv);
    Surface s = Surface(seen.r * seen.r, seen.g, smoothstep(0.495, 0.505, seen.b), clamp(1.0 - 2.0 * seen.b, 0.0, 1.0), seen.a * HIGHEST);
    vec2 place = ground_at(p, s.height).xy;
    float front_light = light_of_front(place);
    vec3 dark = vec3(0.0), light = vec3(0.0);
    if (iLight < 1.0) dark = night(s, p, place.y, front_light, texture(iChannel2, uv).rgb);
    if (iLight > 0.0) light = day(s, front_light);
    fragColor = vec4(mix(dark, light, iLight) + (hash(ivec2(fragCoord)) - 0.5) * 1.5 / 255.0, 1.0);
}
