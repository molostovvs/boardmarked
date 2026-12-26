const vec3 ZENITH = vec3(0.022, 0.032, 0.058), BLUE_HOUR = vec3(0.140, 0.205, 0.280);
const vec3 AFTERGLOW_ABOVE = vec3(0.330, 0.268, 0.215), CLOUD_AT_DUSK = vec3(0.105, 0.110, 0.140);
const vec3 PALE_ZENITH = vec3(0.835, 0.865, 0.890), PALE_LOW_SKY = vec3(0.940, 0.930, 0.910);
const vec3 CLOUD_BY_DAY = vec3(0.780, 0.795, 0.815);
const float SUN_AZIMUTH = 0.55;

float layered_noise(vec2 p) {
    float sum = 0.0, weight = 0.5;
    for (int i = 0; i < 5; i++) {
        sum += weight * noise(p);
        p = p * 2.03 + vec2(17.3, 9.1);
        weight *= 0.5;
    }
    return sum;
}

float cloud_at(vec2 p) {
    float drift = 0.30 * sin(turns(1)), flattened = 1.0 / (0.16 + 0.55 * (p.y - HORIZON));
    vec2 q = vec2(p.x * 0.55 + drift, 1.0) * flattened;
    q.x += 0.35 * (p.y - HORIZON);
    float wisps = layered_noise(vec2(q.x * 0.9, q.y * 3.1) + 0.9 * layered_noise(q * vec2(0.8, 2.0) + 40.0));
    return smoothstep(0.46, 0.74, wisps);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float elevation = max(p.y - HORIZON, 0.0), aside = p.x - SUN_AZIMUTH;
    float near_sun = 0.45 + 0.55 * exp(-0.30 * aside * aside);
    vec2 up_the_screen = vec2(0.0, 0.035);
    float cloud = p.y > HORIZON ? cloud_at(p) : 0.0;
    float lit_from_below = cloud * clamp(1.0 - 1.4 * cloud_at(max(p - up_the_screen, vec2(-9.0, HORIZON))), 0.0, 1.0);
    float cover = cloud * smoothstep(0.0, 0.16, elevation) * exp(-0.55 * elevation);

    vec3 dusk = ZENITH + BLUE_HOUR * exp(-0.80 * elevation) + AFTERGLOW_ABOVE * near_sun * exp(-2.0 * elevation);
    dusk += param_glow * near_sun * (0.46 * exp(-3.2 * elevation) + 0.22 * exp(-10.0 * elevation));
    dusk = mix(dusk, CLOUD_AT_DUSK * exp(-0.6 * elevation) + 0.45 * dusk, 0.55 * cover);
    dusk += param_glow * near_sun * 0.20 * lit_from_below * exp(-1.9 * elevation);

    vec3 day = mix(PALE_ZENITH, PALE_LOW_SKY, exp(-1.3 * elevation));
    day = mix(day, param_glow, near_sun * 0.8 * exp(-2.4 * elevation));
    day = mix(day, CLOUD_BY_DAY, 0.42 * cover);
    day += 0.03 * lit_from_below * exp(-0.8 * elevation);

    fragColor = vec4(mix(dusk, day, iLight), 1.0);
}
