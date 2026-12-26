const float LIGHT_OF_THE_FALL = 0.40;
const int STEPS = 16;

void mainImage(out vec4 surface, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, place = ground_of_map(uv);
    vec4 here = texture(iChannel0, uv);
    float reach = 0.03 + 0.004 * place.y, before = 0.0, thickness = 0.0, shadow = 0.0;
    for (int i = 0; i < STEPS; i++) {
        vec3 there = texture(iChannel0, map_of_ground(place + TO_LIGHT * reach)).xyz;
        thickness += max(there.x - here.x - GRAZING_CLIMB * reach + 0.01, 0.0) * (reach - before);
        float peak = there.z + 0.1, above_ray = peak - here.x - LIGHT_CLIMB * reach, above_clouds = 2.0 * (peak - there.x);
        shadow = max(shadow, min(above_ray, above_clouds) / (0.05 + 0.08 * reach));
        before = reach;
        reach *= 1.36;
    }
    float light = exp(-thickness * 60.0);
    float near_step = 0.012 * place.y;
    float slope = (texture(iChannel0, map_of_ground(place + TO_LIGHT * near_step)).x - texture(iChannel0, map_of_ground(place - TO_LIGHT * near_step)).x) / (2.0 * near_step);
    light *= 1.0 - smoothstep(-0.55, 0.55, slope);
    float around = 0.0, wide = 0.22 + 0.02 * place.y;
    for (int i = 0; i < 4; i++) around += 0.25 * texture(iChannel0, map_of_ground(place + wide * vec2(i / 2 * 2 - 1, i % 2 * 2 - 1))).x;
    float crest = (here.x - around) * (1.0 - here.y);
    light *= 1.0 - smoothstep(0.0, 1.0, shadow);
    surface = vec4(here.x, mix(light, clamp(LIGHT_OF_THE_FALL + 0.45 * here.w, 0.0, 1.0), here.y), crest, 1.0);
}
