struct Lamp { vec2 place; float size; vec3 light; };

const int LAMPS = 5;
const Lamp LAMP[LAMPS] = Lamp[](
    Lamp(vec2(0.50, -0.36), 0.062, vec3(0.330, 0.225, 0.130)), Lamp(vec2(0.61, -0.30), 0.040, vec3(0.190, 0.130, 0.080)),
    Lamp(vec2(0.70, -0.33), 0.034, vec3(0.110, 0.082, 0.056)), Lamp(vec2(-0.42, -0.37), 0.048, vec3(0.160, 0.112, 0.070)),
    Lamp(vec2(-0.30, -0.31), 0.030, vec3(0.075, 0.058, 0.044)));
const vec3 HIGH_NIGHT = vec3(0.014, 0.018, 0.028), HORIZON_NIGHT = vec3(0.058, 0.072, 0.096), SNOW_NIGHT = vec3(0.032, 0.040, 0.054);
const float HORIZON = -0.40;

vec3 night_outside(vec2 p) {
    float hills = HORIZON + 0.05 * sin(p.x * 1.7 + 0.6) + 0.03 * sin(p.x * 4.1 + 2.0);
    vec3 sky = mix(HORIZON_NIGHT, HIGH_NIGHT, smoothstep(0.0, 1.1, p.y - hills));
    return mix(SNOW_NIGHT, sky, smoothstep(-0.16, 0.16, p.y - hills));
}

vec3 lamps(vec2 p) {
    vec3 light = vec3(0.0);
    for (int i = 0; i < LAMPS; i++) {
        float from_lamp = length(p - LAMP[i].place * vec2(aspect() / 1.3, 1.0)) / LAMP[i].size;
        float flicker = 1.0 + 0.10 * sin(TAU * iTime / LOOP_SECONDS * float(97 + 31 * i));
        light += flicker * LAMP[i].light * (0.8 * smoothstep(1.35, 0.55, from_lamp) + 0.25 * exp(-from_lamp * from_lamp * 0.16));
    }
    return light * param_lamps;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float film = 1.0 - exp(-2.2 * param_ice * texture(iChannel0, uv).r);
    vec2 edge = vec2(aspect(), 1.0) - abs(p);
    film += 0.55 * exp(-min(edge.x, edge.y) / 0.055) * (0.4 + value_noise(p * 9.0)) * (1.0 - film);
    float hoar = random(uint(fragCoord.x * 720.0 / iResolution.y) * 8192u + uint(fragCoord.y * 720.0 / iResolution.y));
    film *= 0.72 + 0.56 * hoar * hoar;
    vec3 color = vec3(0.0);
    if (iLight < 1.0) {
        vec3 glow = lamps(p);
        color += (1.0 - iLight) * (night_outside(p) + glow * (1.0 - 0.45 * film) + param_color * film * (0.125 + 0.7 * glow));
    }
    if (iLight > 0.0) {
        vec3 day = PAPER - vec3(0.030, 0.022, 0.012) * smoothstep(0.6, -1.0, p.y);
        color += iLight * mix(day, param_color, 0.20 * film);
    }
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
