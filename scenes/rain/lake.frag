#include "shore.glsl"
#include "boat.glsl"

const float SHORE_WATER = 0.006, STEEPEST_IN_INK = 0.40;

vec3 water(vec2 p, vec2 slope, float depth, float rain) {
    vec3 view = vec3(p, FOCAL_LENGTH), normal = normalize(vec3(-slope.x, 1.0, -slope.y));
    vec3 mirrored = reflect(view, normal);
    vec2 seen = vec2(mirrored.x, max(mirrored.y, 0.0)) * FOCAL_LENGTH / max(mirrored.z, 0.05);
    float gentle = STEEPEST_IN_INK * depth;
    vec2 seen_in_calm = vec2(p.x, depth), bent = clamp((seen - seen_in_calm) / gentle, -8.0, 8.0);
    seen = mix(seen, seen_in_calm + gentle * tanh(bent), iLight);
    float facing = clamp(-dot(normalize(view), normal), 0.0, 1.0);
    float reflected = 0.32 + 0.68 * pow(1.0 - facing, 3.0);
    vec3 color = mix(wash(vec3(0.006, 0.010, 0.014), 0.38), hills(sky(seen), seen, 0.02 + 0.16 * depth, rain), reflected);
    if (iLight < 1.0) color += (1.0 - iLight) * lamp_reflections(seen, vec2(0.0045 + 0.047 * depth, 0.05 + 0.25 * depth));
    return color;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y - vec2(0.0, HORIZON);
    float pixel = 2.0 / iResolution.y, depth = -p.y;
    float rain = smoothstep(0.35, 0.95, gust(iTime, p.x));
    vec3 color;
    if (depth < SHORE_WATER) {
        color = hills(sky(p), p, pixel, rain) + (1.0 - iLight) * lamp_halos(p);
    } else {
        vec2 slope = texture(iChannel0, fragCoord / iResolution.xy).xy;
        color = with_boat(water(p, slope, depth, rain), p, slope, pixel);
    }
    float mist = exp(-abs(p.y) / 0.035) * (0.35 + 0.65 * smooth_noise(vec2(p.x * 1.3 + 3.0 * sin(2.0 * loop_angle()), 3.0)));
    color = mix(color, wash(vec3(0.120, 0.146, 0.170), 0.06), mist * (0.25 + 0.35 * rain));
    fragColor = vec4(color * mix(param_brightness, 1.0, iLight) + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
