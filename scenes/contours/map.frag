layout(location = 0) in float height;
layout(location = 1) in vec2 climb_per_pixel;
layout(location = 2) in vec2 place;
layout(location = 0) out vec4 color;

const float HEIGHT_RANGE = 6.0, LEVELS_PER_STRONG_LINE = 5.0;
const vec2 FROM_UPPER_LEFT = normalize(vec2(1.0, -1.0));
const vec3 LOWLAND = vec3(0.876, 0.900, 0.860), UPLAND = vec3(0.956, 0.940, 0.898), SUMMIT = vec3(0.900, 0.850, 0.788);
const vec3 SHALLOWS = vec3(0.845, 0.895, 0.908), DEEP_WATER = vec3(0.755, 0.832, 0.862), WATER_INK = vec3(0.380, 0.530, 0.600);
const float WATER_LEVEL = -1.0625;

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float vignette(vec2 p) {
    p *= vec2(0.8, 0.7);
    return 1.0 - 0.45 * dot(p, p);
}

vec3 printed_map(float line, float strong, float facing_light, float climb_per_reference_pixel) {
    float pixels_from_shore = (height - WATER_LEVEL) / (climb_per_reference_pixel + 1e-5);
    float dry = smoothstep(-0.5, 0.5, pixels_from_shore), shore = smoothstep(2.0, 0.8, abs(pixels_from_shore));
    vec3 land = mix(mix(LOWLAND, UPLAND, smoothstep(-1.0, 0.3, height)), SUMMIT, smoothstep(0.2, 2.2, height));
    float shade = 0.10 * facing_light * smoothstep(0.0, 0.012, climb_per_reference_pixel);
    vec3 water = mix(SHALLOWS, DEEP_WATER, smoothstep(0.0, 0.9, WATER_LEVEL - height));
    vec3 ground = mix(water, land * (1.0 + shade), dry), ink = mix(WATER_INK, param_color, dry);
    return mix(mix(ground, ink, line * (0.38 + 0.37 * strong)), WATER_INK, 0.75 * shore);
}

void main() {
    float unit = iResolution.y / 1440.0, climb = length(climb_per_pixel);
    float spacing = HEIGHT_RANGE / float(param_levels);
    float level = height / spacing, levels_per_pixel = climb / spacing + 1e-5;
    float nearest = round(level), strong = mod(nearest, LEVELS_PER_STRONG_LINE) == 0.0 ? 1.0 : 0.0;
    float pixels_to_line = abs(level - nearest) / levels_per_pixel;
    float half_width = (0.60 + 0.45 * strong) * unit;
    float not_a_blot_on_flat_ground = smoothstep(0.0, 0.004, levels_per_pixel * unit);
    float line = clamp(half_width + 0.5 - pixels_to_line, 0.0, 1.0) * not_a_blot_on_flat_ground;

    float facing_light = dot(climb_per_pixel, FROM_UPPER_LEFT) / (climb + 1e-5);
    float line_light = line * (0.42 + 0.38 * strong) * (0.72 + 0.55 * facing_light);
    float ground_light = 0.030 + 0.020 * height + 0.055 * facing_light * smoothstep(0.0, 0.012, climb * unit);
    float noise = grain(gl_FragCoord.xy) * 2.0 / 255.0;
    vec3 picture = param_color * ((line_light + ground_light) * vignette(place) + noise);
    if (iLight > 0.0) picture = mix(picture, printed_map(line, strong, facing_light, climb * unit) + noise, iLight);
    color = vec4(picture, 1.0);
}
