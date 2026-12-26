const vec3 DEEP = vec3(0.014, 0.027, 0.040), UPPER = vec3(0.056, 0.104, 0.138);
const float THINNED = 0.85;
const vec3 PAPER = vec3(0.972, 0.966, 0.950);

vec3 water(vec2 p) {
    float t = 3.0 * TAU * iTime / LOOP_SECONDS;
    vec2 from_light = p - vec2(0.35 * iResolution.x / iResolution.y, 2.1);
    float bearing = from_light.x / -from_light.y;
    float shafts = 0.5 + 0.22 * sin(9.0 * bearing + 5.0 * t) + 0.16 * sin(17.0 * bearing - 8.0 * t + 1.0) + 0.12 * sin(31.0 * bearing + 11.0 * t + 2.0);
    float depth = 0.5 - 0.5 * p.y;
    float light = exp(-1.9 * depth) * exp(-0.75 * bearing * bearing) * (0.70 + 0.45 * shafts * (1.0 - 0.6 * depth));
    return DEEP + UPPER * light;
}

vec3 underwater(vec2 p, vec2 uv) {
    vec2 light = texture(iChannel0, uv).rg + 0.55 * texture(iChannel1, uv).rg;
    vec3 lit = param_color * light.r + warm_tint() * light.g;
    return water(p) + lit / (1.0 + 0.7 * max(lit.r, lit.b));
}

float wet_paper(vec2 p) {
    const float GOLDEN_ANGLE = 2.3999632;
    float t = 3.0 * TAU * iTime / LOOP_SECONDS;
    vec2 warped = p + 0.35 * vec2(sin(1.7 * p.y + 0.6 * p.x + t), cos(1.3 * p.x - 0.8 * p.y - t));
    float cloud = 0.16 * value_noise(p * 7.0) + 0.07 * value_noise(p * 23.0);
    for (int i = 0; i < 6; i++) {
        float n = float(i), frequency = 1.0 + 0.62 * n;
        vec2 direction = vec2(cos(n * GOLDEN_ANGLE), sin(n * GOLDEN_ANGLE));
        cloud += 0.42 / (1.6 + n) * sin(frequency * dot(direction, warped) + 1.9 * n * n + (mod(n, 2.0) * 2.0 - 1.0) * t);
    }
    float wash = smoothstep(-0.06, 0.20, cloud), dried_edge = exp(-pow((cloud - 0.02) / 0.022, 2.0));
    return 0.040 * wash * (1.0 - 0.5 * clamp(cloud, 0.0, 1.0)) + 0.012 * dried_edge;
}

vec3 on_paper(vec2 p, vec2 uv) {
    vec2 q = p * 720.0;
    vec2 wobble = vec2(value_noise(q / 13.0), value_noise(q / 13.0 + 70.0)) - 0.5;
    vec2 place = uv + wobble * 5.0 / 1440.0 * vec2(iResolution.y / iResolution.x, 1.0);
    vec2 dry = texture(iChannel0, place).rg, wet = texture(iChannel1, place).rg;
    float tooth = value_noise(q / 1.6) * 0.6 + value_noise(q / 3.7 + 9.0) * 0.4;
    float wetness = smoothstep(0.35, 0.75, value_noise(q / 60.0 + 30.0));
    vec2 pigment = mix(dry, wet, 0.25 + 0.45 * wetness) + 0.9 * max(dry - wet, 0.0) * (1.0 - 0.6 * wetness);
    pigment *= 0.72 + 0.56 * tooth;
    pigment *= THINNED / (1.0 + 0.55 * (pigment.r + pigment.g));
    float thin_wash = wet_paper(p) * (0.7 + 0.6 * tooth) * (1.0 - 0.4 * p.y);
    vec3 blue = -log(max(param_color, 0.02));
    vec3 absorbed = blue * pigment.r + blue * blue * thin_wash - log(warm_tint()) * pigment.g;
    return PAPER * (0.985 + 0.02 * tooth) * exp(-1.25 * absorbed);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec3 color = vec3(0.0);
    if (iLight < 1.0) color += (1.0 - iLight) * underwater(p, uv);
    if (iLight > 0.0) color += iLight * on_paper(p, uv);
    fragColor = vec4(color + vec3(grain(fragCoord), grain(fragCoord + 61.0), grain(fragCoord + 127.0)) * 1.5 / 255.0, 1.0);
}
