layout(location = 0) out vec2 place;
layout(location = 1) out vec2 slope;
layout(location = 2) out float lost_slope;
layout(location = 3) out float gust;
layout(location = 4) flat out vec3 moon;
layout(location = 5) out vec3 haze;
layout(location = 6) out vec3 from_eye;

const float ROWS = 240.0, COLUMNS = 300.0, FARTHEST = 5000.0, ROWS_NARROW_TO_HORIZON = 1.35, UNDER_THE_EYE = 1.0;
const float SIDE_MARGIN = 3.5, WAVES_LOOK_FLAT_BEYOND = 180.0;
const float LONGEST = 95.0, SHORTEST = 9.0, STEEPNESS_OF_SWELL = 0.046, STEEPNESS_OF_WAVES = 0.045;
const int WAVES = 18, WAVES_THAT_LIFT_THE_VIEWER = 6;
const vec2 VIEWER = vec2(0.0, 4.0);

void main() {
    float row = float(gl_InstanceIndex + (gl_VertexIndex & 1));
    float lowest = (1.0 + HORIZON) / FOCAL_LENGTH * 1.05, highest = EYE_HEIGHT / FARTHEST;
    float down = row / ROWS;
    float drop = highest + (lowest - highest) * pow(down, ROWS_NARROW_TO_HORIZON) + UNDER_THE_EYE * pow(down, 45.0);
    float drop_per_row = lowest * ROWS_NARROW_TO_HORIZON * pow(max(down, 0.5 / ROWS), ROWS_NARROW_TO_HORIZON - 1.0) / ROWS;
    float depth = EYE_HEIGHT / drop, depth_per_row = depth * depth / EYE_HEIGHT * drop_per_row;
    float across = float(gl_VertexIndex >> 1) / COLUMNS * 2.0 - 1.0;
    vec2 flat_place = vec2(across * (1.03 * aspect() / FOCAL_LENGTH * depth + SIDE_MARGIN), depth);

    vec3 moved = vec3(0.0), viewer_moved = vec3(0.0);
    vec2 sum = vec2(0.0);
    float lost = 0.0, squeezed = 1.0;
    for (int i = 0; i < WAVES; i++) {
        float n = float(i) + 0.5;
        float size = LONGEST * pow(SHORTEST / LONGEST, n / float(WAVES));
        float spread = mix(0.5, 1.9, n / float(WAVES));
        float turn = spread * (fract(n * 0.618034 + 0.31) - 0.5) + 0.15;
        vec2 direction = vec2(WIND.x * cos(turn) - WIND.y * sin(turn), WIND.x * sin(turn) + WIND.y * cos(turn));
        float wave_number = TAU / size;
        float steepness = param_swell * (i < WAVES_THAT_LIFT_THE_VIEWER ? STEEPNESS_OF_SWELL : STEEPNESS_OF_WAVES);
        float turn_per_row = wave_number * direction.y * depth_per_row;
        float seen = exp(-0.12 * turn_per_row * turn_per_row) * seen_as_wave_at_this_speed(wave_number);
        float moment = TAU * fract(n * 0.754878) - turning(wave_number);
        float phase = wave_number * dot(direction, flat_place) + moment;
        float amplitude = steepness * seen / wave_number;
        if (i < WAVES_THAT_LIFT_THE_VIEWER) {
            float viewer_phase = wave_number * dot(direction, VIEWER) + moment;
            viewer_moved += vec3(-direction * sin(viewer_phase), cos(viewer_phase)) * steepness / wave_number;
        }
        moved += vec3(-direction * sin(phase), cos(phase)) * amplitude;
        sum -= direction * steepness * seen * sin(phase);
        squeezed -= steepness * seen * cos(phase);
        lost += 0.5 * steepness * steepness * (1.0 - seen * seen);
    }
    place = flat_place + moved.xy;
    slope = sum / max(squeezed, 0.4);
    lost_slope = lost;
    moon = moon_direction();
    gust = 1.0 + 0.13 * (sin(0.031 * place.x + 0.017 * place.y) + sin(0.047 * place.y - 0.021 * place.x + 1.0) + sin(0.013 * place.x - 0.071 * place.y + 2.0));
    float far_away = depth / WAVES_LOOK_FLAT_BEYOND;
    moved.z /= 1.0 + far_away * far_away;
    from_eye = vec3(place, moved.z - EYE_HEIGHT) - viewer_moved;
    haze = sky_light(vec3(normalize(from_eye.xy), 0.0), moon);
    vec2 screen = vec2(from_eye.x * FOCAL_LENGTH / aspect(), HORIZON * from_eye.y + from_eye.z * FOCAL_LENGTH);
    if (gl_InstanceIndex + (gl_VertexIndex & 1) == int(ROWS)) screen.y = min(screen.y, -1.1 * from_eye.y);
    gl_Position = vec4(screen, 0.0, from_eye.y);
}
