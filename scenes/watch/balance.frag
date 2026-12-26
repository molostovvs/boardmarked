#include "surface.glsl"
layout(location = 2) flat in float middle_of_swing;
layout(location = 3) flat in float half_swing;
layout(location = 4) flat in float angle_at[MOMENTS];
layout(location = 10) flat in vec2 middle_of_arm[3];

float share_of_period_before(float angle, float period, float half_width) {
    float x = angle / period + 0.5, whole = floor(x);
    return whole * 2.0 * half_width + clamp((x - whole - 0.5) * period + half_width, 0.0, 2.0 * half_width);
}

float swept(float r, float direction, float period, float widest) {
    float half_width = min(widest, 0.5 * period);
    float softness = min(max(pixel / r, 1.2 * too_fast_to_follow()), 0.5 * period), blurred = half_swing + 0.5 * softness;
    float from_middle = abs(fold(direction - middle_of_swing, period));
    if (from_middle > half_width + blurred) return 0.0;
    if (from_middle < half_width - blurred) return 1.0;
    float sum = 0.0, weights = 0.0;
    for (int i = 0; i < MOMENTS - 1; i++) {
        float weight = mix(float(min(i + 1, MOMENTS - 1 - i)), 1.0, too_fast_to_follow());
        weights += weight;
        float middle = 0.5 * (angle_at[i] + angle_at[i + 1]);
        float width = max(abs(angle_at[i + 1] - angle_at[i]), softness);
        sum += weight * (share_of_period_before(direction - middle + 0.5 * width, period, half_width)
            - share_of_period_before(direction - middle - 0.5 * width, period, half_width)) / width;
    }
    return sum / weights;
}

float half_angle(float r, float center_radius, float radius) {
    float x = radius * radius - (r - center_radius) * (r - center_radius);
    return x > 0.0 ? sqrt(x) / r : 0.0;
}

const float BALANCE_RADIUS = 0.90, BALANCE_RIM = 0.795, SCREWS = 18.0, ARM_PERIOD = TAU / 3.0;

float arm_half_angle(float r) {
    float flare = 0.030 * exp(-(r - 0.13) / 0.05) + 0.030 * exp(-(BALANCE_RIM - r) / 0.045);
    return asin(clamp((0.036 + flare) / r, 0.0, 1.0));
}

bool may_meet_an_arm(vec2 p, float r) {
    const float WIDEST_ARM = 0.090;
    float across = 1e3;
    for (int i = 0; i < 3; i++) if (dot(p, middle_of_arm[i]) > 0.0) across = min(across, abs(p.x * middle_of_arm[i].y - p.y * middle_of_arm[i].x));
    return r < 0.13 || across < WIDEST_ARM + r * (half_swing + max(pixel / r, 1.2 * too_fast_to_follow()));
}

Layer swept_part(Look look, vec2 p, float direction, float period, float half_width) {
    float r = length(p), edge_width = mix(0.8 * BEVEL, 1.6 * pixel, iLight) / r;
    float whole = swept(r, direction, period, half_width);
    if (whole == 0.0) return Layer(vec3(0.0), 0.0);
    float flat_share = swept(r, direction, period, max(half_width - edge_width, 0.0)) / max(whole, 1e-3);
    float light = SURFACE_IN_THE_DARK + SURFACE_IN_THE_LIGHT * brushed(place, around(p)) * circular_grooves(r);
    vec3 metal = look.metal * param_contrast * mix(0.34, light, flat_share);
    return Layer(mix(metal, mix(param_color, look.wash, flat_share), iLight), whole);
}

Layer rim_or_hub(Look look, vec2 p, float r) {
    float rim = max(r - BALANCE_RADIUS, BALANCE_RIM - r), hub = r - 0.125;
    if (is_outside(min(rim, hub))) return Layer(vec3(0.0), 0.0);
    vec2 outward = hub < rim || r > 0.5 * (BALANCE_RIM + BALANCE_RADIUS) ? p / r : -p / r;
    return painted_with(look, min(rim, hub), outward, brushed(place, around(p)) * circular_grooves(r));
}

float direction_of(vec2 p) { return atan(p.y, p.x); }

vec4 balance() {
    vec2 p = place - BALANCE, s = p - shadow_offset(0.10);
    float r = length(p), shadow_r = length(s);
    Look brass = Look(param_color, BRASS_WASH);
    vec4 result = shadow(max(shadow_r - BALANCE_RADIUS, BALANCE_RIM - shadow_r), 0.05, 0.65);
    if (shadow_r < BALANCE_RIM && may_meet_an_arm(s, shadow_r)) {
        float arm = swept(shadow_r, direction_of(s) + 0.5 * ARM_PERIOD, ARM_PERIOD, arm_half_angle(max(shadow_r, 0.05)) + 0.01);
        result = max(result, shadow(-1.0, 0.05, 0.55) * arm);
    }
    if (r > 0.08 && r < 0.200) {
        put(result, swept_part(STEEL_LOOK, p, direction_of(p), TAU, radians(24.0)));
        float jewel = half_angle(r, IMPULSE_JEWEL_RADIUS, 0.025);
        if (jewel > 0.0) put(result, Layer(param_jewels * mix(0.7, 1.0, iLight), swept(r, direction_of(p), TAU, jewel)));
    }
    if (r > BALANCE_RADIUS - 0.01 && r < BALANCE_RADIUS + 0.030 + pixel) {
        Layer screw = swept_part(brass, p, direction_of(p), TAU / SCREWS, 0.020 / r);
        screw.cover *= inside(r - BALANCE_RADIUS - 0.030, pixel);
        put(result, screw);
    }
    if (r > 0.10 && r < BALANCE_RIM + 0.01 && may_meet_an_arm(p, r))
        put(result, swept_part(brass, p, direction_of(p) + 0.5 * ARM_PERIOD, ARM_PERIOD, arm_half_angle(r)));
    put(result, rim_or_hub(brass, p, r));
    return result;
}

void main() {
    pixel = world_pixel();
    color = balance();
}
