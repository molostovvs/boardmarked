const vec3 NIGHT = vec3(0.008, 0.010, 0.017);

vec3 seen_at_night(vec4 galaxy) {
    float redder = 1.0 - galaxy.a;
    vec3 warm = param_core * galaxy.r * mix(vec3(1.0), vec3(1.0, 0.86, 0.70), redder);
    vec3 cool = param_arms * galaxy.g * mix(vec3(1.0), vec3(1.0, 0.90, 0.80), redder);
    vec3 dark = NIGHT + param_brightness * (warm + cool);
    return dark / (1.0 + 0.55 * max(dark.r, dark.b));
}

vec3 photographed(vec4 galaxy, vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float uneven = noise(p * 0.9 + 3.0, 40) * 0.6 + noise(p * 2.7, 41) * 0.4 - 0.5;
    float corners = dot(uv - 0.5, uv - 0.5);
    float exposed = 1.0 - exp(-1.60 * param_brightness * (galaxy.r + 0.95 * galaxy.g));
    float emulsion = grain(floor(fragCoord)) * 0.6 + (noise(fragCoord / 1.7, 50) - 0.5) * 0.8;
    float density = 0.80 * exposed + 0.035 * uneven + 0.07 * corners + emulsion * (0.030 + 0.10 * exposed * (1.0 - exposed));
    return mix(PLATE, SILVER, density);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec4 galaxy = texture(iChannel0, fragCoord / iResolution.xy);
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color += (1.0 - iLight) * seen_at_night(galaxy);
    if (iLight > 0.0) color += iLight * photographed(galaxy, fragCoord);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
