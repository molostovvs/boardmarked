layout(location = 0) in vec2 place;
layout(location = 1) in vec2 slope;
layout(location = 2) in float lost_slope;
layout(location = 3) in float gust;
layout(location = 4) flat in vec3 moon;
layout(location = 5) in vec3 haze;
layout(location = 6) in vec3 from_eye;
layout(location = 0) out vec4 color;

const mat2 TURN_A = mat2(0.80, 0.60, -0.60, 0.80), TURN_B = mat2(0.92, -0.39, 0.39, 0.92);

float level(float tile, float across, float along) {
    float texels = float(textureSize(iChannel0, 0).y);
    return log2(max(sqrt(across * along) * 2.1 * texels / tile, 1.0));
}

float kept(float texel_level) { return exp2(-0.5 * texel_level * texel_level * 0.35); }

float blur_by_motion(float wave_number) {
    float turned = PACE * PACE * GRAVITY * wave_number * iTimeDelta * iTimeDelta;
    return 0.4 * min(turned, 1.0);
}

void main() {
    float distance_ = length(from_eye);
    vec3 to_eye = -from_eye / distance_;
    float across = 2.0 / (FOCAL_LENGTH * iResolution.y) * from_eye.y;
    float seen_from_above = max(dot(to_eye, normalize(vec3(-slope, 1.0))), 0.0);
    float along = across / max(seen_from_above, 0.0015);

    float level_a = level(19.0, across, along), level_b = level(4.1, across, along);
    vec2 ripples = 0.105 * textureLod(iChannel0, place / 19.0, level_a).rg;
    ripples += 0.090 * (textureLod(iChannel0, TURN_A * place / 13.7, level_a + 0.47).rg * TURN_A);
    ripples += 0.085 * textureLod(iChannel0, place / 4.1, level_b).ba;
    vec2 finest = 0.075 * (textureLod(iChannel0, TURN_B * place / 2.9, level_b + 0.5).ba * TURN_B);
    finest += 0.080 * (textureLod(iChannel0, TURN_A * place / 1.13, level_b + 1.86).ba * TURN_A);
    ripples = (ripples + finest) * gust;
    vec2 s = slope + ripples;

    float kept_a = kept(level_a), kept_b = kept(level_b);
    float rough = 0.0007 + lost_slope + 0.0095 * (1.0 - kept_a * kept_a) + 0.0096 * (1.0 - kept_b * kept_b);
    rough += blur_by_motion(TAU / 4.0) * 0.0095 * kept_a * kept_a + blur_by_motion(TAU / 0.6) * 0.0096 * kept_b * kept_b;
    vec2 change = fwidth(s);
    rough += min(0.12 * dot(change, change), 0.006);

    float turned_away = max(0.7 * sqrt(rough) - dot(vec3(-s, 1.0), to_eye), 0.0);
    s -= turned_away * to_eye.xy;
    vec3 normal = normalize(vec3(-s, 1.0));
    float facing = dot(normal, to_eye);
    float cosine = sqrt(facing * facing + 0.35 * rough);
    float flat_angle = 1.0 - min(cosine, 1.0), flat_angle_cubed = flat_angle * flat_angle * flat_angle;
    float mirror = 0.02 + 0.98 * flat_angle_cubed * mix(1.0, flat_angle * flat_angle, 0.50) / (1.0 + 22.0 * rough);
    vec3 mirrored = reflect(-to_eye, normal);
    mirrored.z = sqrt(mirrored.z * mirrored.z + 0.5 * rough);

    vec3 deep = mix(vec3(0.0030, 0.0058, 0.0090), vec3(0.460, 0.515, 0.550), iLight);
    float toward_viewer = dot(slope + 0.5 * finest, vec2(0.35, 0.94));
    deep *= 1.0 + mix(3.0, 1.0, iLight) * toward_viewer / (1.0 + 4.0 * abs(toward_viewer));
    vec3 light = mix(deep, sky_light(normalize(mirrored), moon), mirror);

    vec3 halfway = to_eye + moon;
    vec2 wanted = -halfway.xy / halfway.z, off = wanted - s;
    float share = exp(-0.5 * dot(off, off) / rough) / (TAU * rough);
    float glint = share * mirror / (4.0 * max(cosine, 0.05));
    light += moonlight() * glint * param_glitter * mix(0.30, 0.16, iLight);

    light = mix(haze, light, exp(-distance_ / mix(900.0, 700.0, iLight)));
    color = vec4(to_screen(light) + grain(gl_FragCoord.xy) * 1.5 / 255.0, 1.0);
}
