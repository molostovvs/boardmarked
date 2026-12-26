#include "land.glsl"

float moon_on_water(vec2 p, vec2 meters) {
    float down = HORIZON - p.y, wide = 0.05 + 0.30 * down;
    float d = (p.x - disk_across()) / wide;
    if (abs(d) > 2.4) return 0.0;
    float x = p.x / (0.10 + down), y = log(down);
    float waves = 0.42 * flowing_noise(vec2(9.0 * x, 46.0 * y), 660) + 0.33 * flowing_noise(vec2(19.0 * x + 3.0 * y, 97.0 * y), 1200)
        + 0.25 * flowing_noise(vec2(37.0 * x - 5.0 * y, 190.0 * y), 1500);
    return exp(-d * d) * (0.16 + 1.9 * smoothstep(0.52, 0.86, waves));
}

vec3 water(vec2 p, vec2 meters) {
    float down = height_on_screen(PLAIN, FIELDS) - p.y;
    float ripples = 0.6 * flowing_noise(vec2(p.x * 7.0, 40.0 * log(max(down + 0.12, 0.01))), 300) + 0.4 * flowing_noise(vec2(p.x * 19.0, 95.0 * log(max(down + 0.12, 0.01))), 540) - 0.5;
    float broad = noise_on_track(meters * vec2(1.0, 1.7), 88.0) - 0.5;
    vec3 high_sky = mix(vec3(0.050, 0.064, 0.090), vec3(0.878, 0.896, 0.906), iLight);
    vec3 color = mix(mist_here, high_sky, smoothstep(-0.05, 0.45, down));
    float mirrored_woods = 0.75 * smoothstep(0.17, 0.0, down + 0.05 * ripples + 0.09 * broad);
    color = mix(color, mix(ink(), mist_here, 0.42), mirrored_woods);
    color *= 1.0 + mix(0.30, 0.035, iLight) * (ripples + broad);
    return color + mix(vec3(0.30, 0.33, 0.35), vec3(0.060, 0.050, 0.030), iLight) * moon_on_water(p, meters);
}

const float MOST_OF_A_BANK = 23.5;

vec4 ground_plane() {
    float away = distance_on_plain(place.y), k = FOCAL_LENGTH / away, moving = TRAIN_SPEED * iTimeDelta;
    vec2 meters = vec2(train() + place.x / k, away);
    float lying_mist = 1.0 - exp(-(away * mix(1.0 / 330.0, 1.0 / 260.0, iLight) * (0.55 + 0.9 * wisps_here)) * param_mist);
    float into_river = RIVER_HALF_WIDTH - abs(from_place(meters.x + 0.25 * (away - 200.0), RIVER));
    float into_lake = min(LAKE_HALF_WIDTH - abs(from_place(meters.x, LAKE)), LAKE_LENGTH - away);
    float soft = 1.3 + 0.5 * moving + 0.010 * away, fades_in = smoothstep(0.0, 0.05, height_on_screen(PLAIN, VALLEY) - place.y);
    if (max(into_river, into_lake) > MOST_OF_A_BANK + soft) return vec4(mix(water(place, meters), mist_here, lying_mist), 1.0) * fades_in;
    float broad = noise_on_track(meters, 66.0), middle = noise_on_track(meters, 13.2), fine = noise_on_track(meters * vec2(1.0, 0.5), 2.2);
    float tufts = smoothstep(0.55, 0.15, moving) * smoothstep(140.0, 60.0, away);
    if (tufts > 0.0) tufts *= noise_on_track(meters * vec2(1.0, 0.4), 0.55) - 0.5;
    float bank = 30.0 * (broad - 0.5) + 12.0 * (middle - 0.5) + 2.0 * (fine - 0.5) + 3.0 * tufts;
    float river = into_river + bank;
    float lake = into_lake + bank;
    float pools = 40.0 * (0.55 * noise_on_track(meters * vec2(1.0, 1.4) + vec2(0.0, 31.0), 60.0) + 0.30 * middle + 0.15 * fine - 0.655) + 3.0 * (fine - 0.5) + 5.0 * tufts;
    float wet = max(max(river, lake), pools);
    float texture = (broad - 0.5) + 0.7 * (middle - 0.5) * smoothstep(8.0, 3.0, moving) + 0.7 * (fine - 0.5) * smoothstep(1.2, 0.3, moving) * smoothstep(150.0, 50.0, away) + 0.7 * tufts;
    vec3 grass = mix(vec3(0.040, 0.050, 0.062), vec3(0.765, 0.788, 0.790), iLight) * (1.0 + mix(1.0, 0.20, iLight) * texture);
    grass *= 1.0 - mix(0.40, 0.05, iLight) * smoothstep(-14.0, 0.0, wet);
    vec3 color = wet < -soft ? grass : mix(grass, water(place, meters), smoothstep(-soft, soft, wet));
    color = mix(color, mist_here, lying_mist);
    return vec4(color, 1.0) * fades_in;
}

void main() { draw(ground_plane()); }
