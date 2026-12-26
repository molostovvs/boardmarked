layout(location = 0) in vec2 plane;
layout(location = 1) flat in vec3 axis;

const float PHASE_SECONDS = 30.0, INNER_TURN_SECONDS = 20.0, SPIRAL = 6.5;
const int PHASES = int(LOOP_SECONDS / PHASE_SECONDS);
const int THREADS = 5;
const float OUTWARD[THREADS] = float[](6.0, 16.0, 42.0, 100.0, 200.0), STRENGTH[THREADS] = float[](0.52, 0.52, 0.58, 0.62, 0.62);
const int AROUND[THREADS] = int[](5, 9, 13, 17, 22);
const float RING_IMPACT = CRITICAL_IMPACT + 0.03, RADIUS_OF_RING_LIGHT = 5.0;
const vec3 NIGHT = vec3(0.017, 0.017, 0.019), NIGHT_CLOUDS = vec3(0.024, 0.022, 0.021);
const vec3 PAPER = vec3(0.950, 0.930, 0.890), INK_BLACK = vec3(0.115, 0.095, 0.080);
const vec3 HOTTEST = vec3(1.0, 0.98, 0.95), RING_LIGHT = vec3(0.95, 0.88, 0.80);

float gas(Crossing c, vec2 across_x, vec2 across_y) {
    float outward = log(c.radius / INNERMOST_STABLE), around = atan(c.place.x, c.place.y);
    float speed = TAU / INNER_TURN_SECONDS * pow(INNERMOST_STABLE / c.radius, 1.5);
    float pixel_outward = length(vec2(across_x.x, across_y.x)), turned_in_frame = 0.5 * speed * iTimeDelta / TAU;
    float broad = 0.0, fine = 0.0;
    for (int phase = 0; phase < 2; phase++) {
        float progress = iTime / PHASE_SECONDS + 0.5 * float(phase), age = fract(progress), seconds = age * PHASE_SECONDS;
        int seed = (int(progress) % PHASES) * 16 + 8 * phase;
        float presence = sin(PI * age);
        float turns = (around - speed * seconds + SPIRAL * outward) / TAU, winding = SPIRAL + 1.5 * speed * seconds;
        float pixel_turns = length(vec2(across_x.y + winding * across_x.x, across_y.y + winding * across_y.x)) / TAU + turned_in_frame;
        float wide = noise(outward * 2.2, turns, 3, seed);
        broad += presence * wide;
        float wandering = outward + 0.035 * wide;
        for (int i = 0; i < THREADS; i++) {
            float waves_in_pixel = pixel_outward * OUTWARD[i] + pixel_turns * float(AROUND[i]);
            float strength = presence * STRENGTH[i] * smoothstep(0.85, 0.25, waves_in_pixel);
            if (strength > 0.0) fine += strength * noise(wandering * OUTWARD[i], turns, AROUND[i], seed + 1 + i);
        }
    }
    return exp(2.7 * fine + 2.1 * broad - 0.75);
}

float turn_between(vec2 place, vec2 change) { return place.y * change.x - place.x * change.y; }

vec3 glowing(float light) {
    vec3 dull = param_color * mix(param_color, vec3(1.0), 0.4), bright = mix(param_color, HOTTEST, 0.85);
    return light * mix(dull, bright, smoothstep(0.1, 0.95, light));
}

vec4 gas_layer(Crossing c, float share) {
    float outward = log(c.radius);
    vec2 across_x = vec2(dFdx(outward), turn_between(c.place, dFdx(c.place)));
    vec2 across_y = vec2(dFdy(outward), turn_between(c.place, dFdy(c.place)));
    if (c.radius > OUTER_EDGE || c.radius < INNER_EDGE) return vec4(0.0);
    float resolved = smoothstep(0.3, 0.06, length(vec2(across_x.x, across_y.x)));
    float spread = param_gas * share * smooth_amount(c.radius) * resolved;
    if (spread <= 0.0) return vec4(0.0);
    float amount = gas(c, across_x, across_y) * spread;
    float light = mix(2.2, 3.0, iLight) * heat(c) * amount;
    light /= 0.9 + light;
    float see_through_light = exp(-1.6 * amount - 1.9 * spread);
    float see_through_ink = exp(-4.0 * amount * amount - 5.0 * smoothstep(0.75, 0.95, spread + 0.25 * amount));
    float opacity = 1.0 - mix(see_through_light, see_through_ink, iLight);
    return vec4(mix(glowing(light), mix(PAPER, param_color, light) * opacity, iLight), opacity);
}

vec3 covered_by(vec4 layer, vec3 behind) { return behind * (1.0 - layer.a) + layer.rgb; }

float photon_ring(View v, float pixel) {
    float from_ring = (v.impact - RING_IMPACT) / pixel;
    if (abs(from_ring) > 3.0) return 0.0;
    float shift = redshift(RADIUS_OF_RING_LIGHT, v);
    return min(1.35 * shift * shift * exp(-from_ring * from_ring / 1.4), 1.0);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    View v = view_through(plane, axis);
    float pixel = max(fwidth(v.impact), 1e-5), from_shadow = v.impact - CRITICAL_IMPACT;
    vec4 upper_side = gas_layer(crossing(v, 0, iChannel0), 1.0);
    vec4 underside = gas_layer(crossing(v, 1, iChannel0), smoothstep(0.55, 1.1, from_shadow));
    vec2 soft = texture(iChannel1, fragCoord / iResolution.xy).rg;
    float haze = soft.r, cloud = soft.g;

    vec3 night = NIGHT + NIGHT_CLOUDS * cloud;
    vec3 paper = mix(PAPER - 0.014 * cloud, param_color, 0.42 * haze * (0.4 + cloud) / (1.0 + haze));
    vec3 color = mix(INK_BLACK * iLight, mix(night, paper, iLight), smoothstep(-0.7, 0.7, from_shadow / pixel));
    color = mix(color, mix(RING_LIGHT, PAPER, iLight), photon_ring(v, pixel));
    color = covered_by(upper_side, covered_by(underside, color));
    color += 0.32 * haze * param_color * (1.0 - iLight);
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
