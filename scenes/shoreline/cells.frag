layout(location = 0) in vec2 from_star;
layout(location = 1) in vec3 to_borders;
layout(location = 2) in vec2 place;
layout(location = 3) in vec4 from_corners;
layout(location = 4) flat in vec4 star;
layout(location = 5) flat in vec2 closed;
layout(location = 0) out vec4 color;

const int EARLIER_SHORES = 3;
const float SHORE_AGE[EARLIER_SHORES] = float[](0.085, 0.195, 0.335);
const float SHORE_LIGHT[EARLIER_SHORES] = float[](0.36, 0.20, 0.10);
const vec3 STARLIGHT = vec3(1.0, 0.80, 0.55), STARLIGHT_IN_WATER = vec3(0.62, 0.86, 0.70);
const float MEETING_SIZE = 5.0, LONGEST_FLASH = 40.0, GENTLEST_SLOPE = 0.35;

float light_below(float depth, float pixels_per_depth) {
    float light = exp(-depth / 0.062);
    for (int i = 0; i < EARLIER_SHORES; i++) {
        float later = depth - SHORE_AGE[i], reached = clamp(later * pixels_per_depth + 0.5, 0.0, 1.0);
        light += SHORE_LIGHT[i] * reached * exp(-max(later, 0.0) / (0.05 + 0.25 * SHORE_AGE[i]));
    }
    return light;
}

float light_of_meeting(vec2 pixels_from_corner, float pixels_since) {
    float d = length(pixels_from_corner) / MEETING_SIZE;
    return exp(-d * d) * smoothstep(0.0, 5.0, pixels_since) * exp(-pixels_since / 16.0);
}

void main() {
    float unit = pixel_unit(), size = heights_per_field_unit();
    float distance_to_star = length(from_star), behind = -place.y - distance_to_star;
    if (behind < -3.0 / iResolution.y) discard;
    float slope = max(sqrt(max(2.0 + 2.0 * from_star.y / (distance_to_star + 1e-6), 0.0)), GENTLEST_SLOPE);
    float inside = behind * iResolution.y / slope, line = max(unit, 0.8);
    float age = -star.y * iResolution.y / unit, near = near_the_glow(place.x);
    float under_surface = clamp(inside + 0.5, 0.0, 1.0);
    float to_border = min(min(to_borders.x, to_borders.y), to_borders.z);
    float rim = clamp(1.1 * line + 0.5 - abs(inside - 0.6), 0.0, 1.0) * sqrt(min(unit / line, 1.0));
    float border = clamp(0.75 * line + 0.5 - to_border, 0.0, 1.0) * sqrt(min(unit / line, 1.0));
    float filled = smoothstep(0.0, 18.0, age), cover = under_surface * max(filled, border);

    float depth = max(behind, 0.0) / size, light = light_below(depth, size * iResolution.y / slope);
    float young = exp(-age / 90.0), around_star = exp(-distance_to_star / size / 0.022);
    float flash = 0.80 * (1.0 - 0.7 * filled) * smoothstep(0.0, 9.0, age) * smoothstep(LONGEST_FLASH, 0.0, age) * exp(-distance_to_star / size / 0.034);

    vec3 night = param_water * vec3(0.10, 0.145, 0.19) + vec3(0.004, 0.008, 0.014);
    night += param_water * light * (0.36 + 0.58 * near) * (0.86 + 0.28 * star.z);
    night += param_glow * near * near * 0.30 * exp(-depth / 0.030);
    night += STARLIGHT_IN_WATER * 0.50 * young * around_star;
    night += (param_water * 0.6 + 0.35) * border * (0.26 * exp(-depth / 0.11) + 0.028);
    float meeting = max(light_of_meeting(from_corners.xy / unit, closed.x / unit), light_of_meeting(from_corners.zw / unit, closed.y / unit));
    night += STARLIGHT_IN_WATER * 0.9 * meeting;
    night = mix(night, mix(vec3(0.72, 0.90, 0.88), param_glow * 0.4 + 0.6, near), rim * (0.45 + 0.45 * near));

    vec3 morning = mix(vec3(0.905, 0.930, 0.920), param_water, min(0.10 + 0.95 * light, 1.0) * (0.86 + 0.14 * star.z));
    morning = mix(morning, param_glow, 0.32 * young * around_star);
    morning = mix(morning, param_glow * 0.90, 0.85 * (1.0 - filled));
    morning = mix(morning, vec3(0.97, 0.98, 0.97), border * (0.20 + 0.35 * light));
    morning = mix(morning, param_water * 0.50, rim * 0.62);
    color = vec4(mix(night, morning, iLight) + grain(gl_FragCoord.xy) * 2.0 / 255.0, 1.0) * cover;
    color.rgb += mix(STARLIGHT, STARLIGHT_IN_WATER, filled) * under_surface * flash * (1.0 - border) * (1.0 - iLight);
}
