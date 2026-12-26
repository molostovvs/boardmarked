layout(location = 0) flat in vec3 light_place_and_size[LIGHTS];
layout(location = 6) flat in vec3 light_color[LIGHTS];
layout(location = 12) flat in vec4 state_of_pane;

const float SOFT_FRONT = 0.012, SOFT_FILM = 0.07, GRAINS_DIFFER_BY = 0.20, REACH_IN_SIZES = 17.5, LIGHT_AT_REACH = 0.03, GLOW_BEHIND_IN_SIZES = 7.0, TURNS_OF_GRAINS = 16.0, TILES_PER_UNIT = 200.0 / 96.0, BRIGHTEST_SHADE_BY_DAY = 0.68, BRIGHTEST_ICE_AT_NIGHT = 0.70;
const vec2 CRYSTALS_FROM_UNTIL = vec2(0.29, 0.86), FILM_FROM_UNTIL = vec2(0.62, 0.90);

vec3 ice_no_brighter_than(float limit) { return param_ice * min(1.0, limit / max(dot(param_ice, vec3(0.3, 0.6, 0.1)), 0.01)); }

vec3 hue_of_lamp() {
    const float NEVER_BLACK = 0.02;
    return (param_lamp + NEVER_BLACK) / (max(param_lamp.r, max(param_lamp.g, param_lamp.b)) + NEVER_BLACK);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float frozen(float cover, float birth, float softness, vec2 from_until, float from_light) {
    float front = mix(from_until.x, from_until.y, state_of_pane.x), thickness_melted = state_of_pane.y - smoothstep(0.0, 2.2, from_light);
    float grown = smoothstep(birth, birth + softness, front), stays = smoothstep(birth, birth + softness, from_until.x);
    return max(stays, grown * smoothstep(thickness_melted - 0.15, thickness_melted + 0.05, cover + 0.6 * (birth - 0.5)));
}

vec2 turned(vec2 v, float angle) { return mat2(cos(angle), sin(angle), -sin(angle), cos(angle)) * v; }

float glint(vec2 pixel, vec2 from_light) {
    const float CELL_PIXELS = 3.6, SHARE_THAT_GLINTS = 0.22;
    vec2 p = pixel * 1440.0 / iResolution.y / CELL_PIXELS, in_cell = fract(p) - 0.5;
    uvec2 cell = uvec2(p);
    float chance = random(cell), angle = TAU * chance / SHARE_THAT_GLINTS, facing = max(dot(from_light, vec2(cos(angle), sin(angle))), 0.0);
    return step(chance, SHARE_THAT_GLINTS) * pow(facing, 40.0) * max(1.0 - 4.0 * dot(in_cell, in_cell), 0.0);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec4 texel = texture(iChannel0, fragCoord / iResolution.xy);
    vec3 film = texture(iChannel1, fragCoord / iResolution.xy).rgb;
    float from_first = distance(p, light_place_and_size[0].xy);
    vec4 grains = texture(iChannel2, on_pane(p) * TILES_PER_UNIT);
    float birth = texel.a > 0.0 ? texel.b / texel.a : 0.0;
    float crystal = texel.a * frozen(texel.a, birth, SOFT_FRONT, CRYSTALS_FROM_UNTIL, from_first);
    float grain_cover = film.r * (0.77 + 0.23 * grains.a) * frozen(film.r, film.g + GRAINS_DIFFER_BY * grains.b, SOFT_FILM, FILM_FROM_UNTIL, from_first);
    float ice = crystal + grain_cover * (1.0 - crystal), mist = 0.75 * film.b;
    vec2 of_crystal = texel.a > 0.0 ? texel.rg / texel.a * 2.0 - 1.0 : vec2(0.0), of_grains = turned(grains.rg * 2.0 - 1.0, TURNS_OF_GRAINS * film.g);
    vec2 doubled = mix(of_grains, of_crystal, crystal / max(ice, 0.001));
    float brightness = length(doubled), fresh = crystal * state_of_pane.w * exp(-max(mix(CRYSTALS_FROM_UNTIL.x, CRYSTALS_FROM_UNTIL.y, state_of_pane.x) - birth, 0.0) * 28.0);
    vec2 along = doubled / max(brightness, 0.05), bent = p + 0.10 * doubled * ice;

    vec3 behind = vec3(0.0), in_ice = vec3(0.0), in_mist = vec3(0.0);
    for (int i = 0; i < LIGHTS; i++) {
        vec2 place = light_place_and_size[i].xy, from = p - place;
        float size = light_place_and_size[i].z, r = length(from);
        if (r > REACH_IN_SIZES * size) continue;
        vec2 radial = from / (r + 0.03);
        float across = clamp(0.5 - 0.5 * dot(along, doubled_angle(radial)), 0.0, 1.0), across_squared = across * across;
        float near = max(exp(-r / (size * 5.0)) - LIGHT_AT_REACH, 0.0), nearest = near * near * sqrt(near), glow = 1.3 * nearest + 0.55 * near;
        if (r < GLOW_BEHIND_IN_SIZES * size) behind += light_color[i] * (0.5 * smoothstep(size * 1.25, size * 0.6, distance(bent, place)) + 0.3 * exp(-r * r / (size * size * 9.0)));
        in_ice += mix(light_color[i] * light_color[i], light_color[i], min(glow, 1.0)) * glow * (0.50 + 1.2 * across_squared * across_squared * across);
        in_mist += light_color[i] * near;
    }
    float sparks = param_glitter * glint(fragCoord, normalize(p - light_place_and_size[0].xy + 0.0001)) * min(3.0 * exp(-from_first / (light_place_and_size[0].z * 4.0)) + 0.2, 1.0);
    float facing_moon = clamp(0.5 - 0.5 * dot(along, vec2(cos(state_of_pane.z + p.x), sin(state_of_pane.z + p.x))), 0.0, 1.0);
    float sheen = 0.55 + 0.70 * facing_moon * facing_moon * facing_moon, visible = 0.14 + 1.3 * brightness + 0.6 * fresh;

    vec3 color = vec3(0.0);
    if (iLight < 1.0) {
        vec3 sky = mix(vec3(0.050, 0.072, 0.120), vec3(0.008, 0.014, 0.032), smoothstep(-0.9, 0.7, p.y));
        vec3 blue = ice_no_brighter_than(BRIGHTEST_ICE_AT_NIGHT);
        vec3 lit = 0.8 * sky + (blue * blue * 0.72 * sheen + 1.7 * in_ice) * visible + 0.8 * sparks * mix(param_lamp, vec3(1.0), 0.5);
        color += (1.0 - iLight) * mix(sky + behind * (1.0 - 0.4 * mist) + mist * (0.085 * blue * blue + 0.20 * in_mist), lit + 0.25 * behind, ice);
    }
    if (iLight > 0.0) {
        vec2 from_sun = (p - light_place_and_size[0].xy) * vec2(0.55, 1.0);
        float sun = dot(behind, vec3(0.33)), dawn = exp(-1.6 * dot(from_sun, from_sun));
        vec3 sun_hue = hue_of_lamp();
        vec3 warm_white = mix(vec3(1.0), sun_hue, 0.38);
        vec3 sky = mix(mix(vec3(0.920, 0.930, 0.945), vec3(0.835, 0.895, 0.955), smoothstep(-0.8, 0.8, p.y)), warm_white, 0.85 * dawn);
        sky = mix(sky, vec3(1.0, 0.995, 0.98), min(2.2 * sun, 1.0));
        vec3 blue = ice_no_brighter_than(BRIGHTEST_SHADE_BY_DAY);
        vec3 shade = mix(mix(blue, vec3(1.0), 0.16), mix(vec3(1.0), sun_hue, 0.60) * vec3(0.95, 0.86, 0.88), 0.85 * dawn);
        sky = mix(sky, mix(shade, vec3(1.0), 0.6), 0.75 * mist * (1.0 - 0.7 * dawn) * (1.0 - min(2.2 * sun, 1.0)));
        vec3 ice_color = mix(shade, vec3(0.99, 0.995, 1.0), clamp(visible * sheen * 1.15, 0.0, 1.0));
        ice_color = mix(ice_color, mix(vec3(1.0), sun_hue, 0.12), min(in_ice.r * (0.25 + visible) * 1.4, 0.95)) + 0.25 * sparks;
        color += iLight * mix(sky, ice_color, ice * 0.9);
    }
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
