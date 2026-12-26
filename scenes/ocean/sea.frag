layout(location = 0) in vec2 place;
layout(location = 1) in vec2 slope;
layout(location = 2) in float lost_slope;
layout(location = 3) in float gust;
layout(location = 4) flat in vec3 moon;
layout(location = 5) in vec3 haze;
layout(location = 6) in vec3 from_eye;
layout(location = 0) out vec4 color;

const mat2 LEFT = mat2(0.80, 0.60, -0.60, 0.80), RIGHT = mat2(0.92, -0.39, 0.39, 0.92);
const float LONG_RIPPLES_VARIANCE = 0.0095, SHORT_RIPPLES_VARIANCE = 0.0096, SMOOTHEST_WATER = 0.0007;
const float TYPICAL_LONG_RIPPLE = 4.0, TYPICAL_SHORT_RIPPLE = 0.6, TEXELS_PER_PIXEL = 2.1;
const vec2 TOWARD_THE_DEEP = vec2(0.35, 0.94);
const vec3 DEEP_AT_NIGHT = vec3(0.0030, 0.0058, 0.0090), DEEP_IN_THE_MORNING = vec3(0.460, 0.515, 0.550);

float level(float tile, float across, float along) {
    float texels = float(textureSize(iChannel0, 0).y);
    return log2(max(sqrt(across * along) * TEXELS_PER_PIXEL * texels / tile, 1.0));
}

float kept_variance(float texel_level) { return exp2(-0.35 * texel_level * texel_level); }

float share_blurred_by_motion(float size) {
    float turned = PACE * PACE * GRAVITY * TAU / size * iTimeDelta * iTimeDelta;
    return 0.2 * min(turned, 1.0);
}

float variance_not_drawn(float variance, float kept, float size) {
    return variance * (1.0 - kept + kept * share_blurred_by_motion(size));
}

vec2 turned_long_ripples(mat2 turn, float smaller, float texel_level) {
    return textureLod(iChannel0, turn * place * smaller / LONG_TILE, texel_level + log2(smaller)).rg * turn;
}

vec2 turned_short_ripples(mat2 turn, float smaller, float texel_level) {
    return textureLod(iChannel0, turn * place * smaller / SHORT_TILE, texel_level + log2(smaller)).ba * turn;
}

void main() {
    float distance_ = length(from_eye);
    vec3 to_eye = -from_eye / distance_;
    float across = 2.0 / (FOCAL_LENGTH * iResolution.y) * from_eye.y;
    float seen_from_above = max(dot(to_eye, normalize(vec3(-slope, 1.0))), 0.0);
    float along = across / max(seen_from_above, 0.0015);

    float long_level = level(LONG_TILE, across, along), short_level = level(SHORT_TILE, across, along);
    vec2 broad = 0.105 * textureLod(iChannel0, place / LONG_TILE, long_level).rg;
    broad += 0.090 * turned_long_ripples(LEFT, 1.39, long_level);
    broad += 0.085 * textureLod(iChannel0, place / SHORT_TILE, short_level).ba;
    vec2 fine = 0.075 * turned_short_ripples(RIGHT, 1.41, short_level) + 0.080 * turned_short_ripples(LEFT, 3.63, short_level);
    vec2 s = slope + (broad + fine) * gust;

    float rough = SMOOTHEST_WATER + lost_slope;
    rough += variance_not_drawn(LONG_RIPPLES_VARIANCE, kept_variance(long_level), TYPICAL_LONG_RIPPLE);
    rough += variance_not_drawn(SHORT_RIPPLES_VARIANCE, kept_variance(short_level), TYPICAL_SHORT_RIPPLE);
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
    mirrored.z = 0.5 * (mirrored.z + sqrt(mirrored.z * mirrored.z + 2.0 * rough));

    vec3 deep = mix(DEEP_AT_NIGHT, DEEP_IN_THE_MORNING, iLight);
    float tilted_to_viewer = dot(slope + 0.5 * fine * gust, TOWARD_THE_DEEP);
    deep *= 1.0 + mix(3.0, 1.0, iLight) * tilted_to_viewer / (1.0 + 4.0 * abs(tilted_to_viewer));
    mirrored = normalize(mirrored);
    vec2 on_screen = vec2(mirrored.x / aspect(), mirrored.z) * FOCAL_LENGTH / max(mirrored.y, 0.3) + vec2(0.0, HORIZON);
    float mirrored_cloud = textureLod(iChannel1, on_screen * 0.5 + 0.5, 0.0).r;
    vec3 light = mix(deep, with_clouds(sky_light(mirrored, moon), mirrored, moon, mirrored_cloud), mirror);

    vec3 halfway = to_eye + moon;
    vec2 wanted = -halfway.xy / halfway.z, off = wanted - s;
    float share = exp(-0.5 * dot(off, off) / rough) / (TAU * rough);
    float glint = share * mirror / (4.0 * max(cosine, 0.05));
    light += moonlight() * glint * param_glitter * mix(0.30, 0.16, iLight);

    light = mix(haze, light, exp(-distance_ / mix(900.0, 700.0, iLight)));
    color = vec4(to_screen(light) + grain(gl_FragCoord.xy) * 1.5 / 255.0, 1.0);
}
