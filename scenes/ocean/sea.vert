layout(location = 0) out vec3 place;
layout(location = 1) out vec2 slope;
layout(location = 2) out float lost_slope;
layout(location = 3) out float gust;
layout(location = 4) flat out vec3 moon;
layout(location = 5) out vec3 haze;

const float ROWS = 240.0, COLUMNS = 300.0, FARTHEST = 5000.0, ROWS_NARROW_TO_HORIZON = 1.35, UNDER_THE_EYE = 1.7;
const int WAVES = 18;

void main() {
    float row = float(gl_InstanceIndex + (gl_VertexIndex & 1));
    float lowest = (1.0 + HORIZON) / FOCAL_LENGTH * 1.05, highest = EYE_HEIGHT / FARTHEST;
    float down = row / ROWS;
    float drop = highest + (lowest - highest) * pow(down, ROWS_NARROW_TO_HORIZON) + UNDER_THE_EYE * pow(down, 45.0);
    float drop_per_row = lowest * ROWS_NARROW_TO_HORIZON * pow(max(down, 0.5 / ROWS), ROWS_NARROW_TO_HORIZON - 1.0) / ROWS;
    float depth = EYE_HEIGHT / drop, depth_per_row = depth * depth / EYE_HEIGHT * drop_per_row;
    float across = (float(gl_VertexIndex >> 1) / COLUMNS * 2.0 - 1.0) * aspect() * 1.12;
    vec2 flat_place = vec2(across / FOCAL_LENGTH * depth, depth);

    vec3 moved = vec3(0.0);
    vec2 sum = vec2(0.0);
    float lost = 0.0;
    for (int i = 0; i < WAVES; i++) {
        float n = float(i) + 0.5;
        float size = 95.0 * pow(9.0 / 95.0, n / float(WAVES));
        float spread = mix(0.5, 1.9, n / float(WAVES));
        float turn = spread * (fract(n * 0.618034 + 0.31) - 0.5) + 0.15;
        vec2 direction = vec2(WIND.x * cos(turn) - WIND.y * sin(turn), WIND.x * sin(turn) + WIND.y * cos(turn));
        float wave_number = TAU / size;
        float steepness = param_swell * (i < 6 ? 0.040 : 0.036);
        float turn_per_row = wave_number * direction.y * depth_per_row;
        float seen = exp(-0.12 * turn_per_row * turn_per_row) * seen_as_wave_at_this_speed(wave_number);
        float phase = wave_number * dot(direction, flat_place) - turning(wave_number) + TAU * fract(n * 0.754878);
        float amplitude = steepness * seen / wave_number;
        moved += vec3(-direction * sin(phase), cos(phase)) * amplitude;
        sum -= direction * steepness * seen * sin(phase);
        lost += 0.5 * steepness * steepness * (1.0 - seen * seen);
    }
    place = vec3(flat_place + moved.xy, moved.z);
    slope = sum;
    lost_slope = lost;
    moon = moon_direction();
    haze = sky_light(vec3(normalize(place.xy), 0.0), moon);
    gust = 1.0 + 0.13 * (sin(0.031 * place.x + 0.017 * place.y) + sin(0.047 * place.y - 0.021 * place.x + 1.0) + sin(0.013 * place.x - 0.071 * place.y + 2.0));
    vec2 screen = vec2(place.x * FOCAL_LENGTH / aspect(), HORIZON * place.y + (place.z - EYE_HEIGHT) * FOCAL_LENGTH);
    if (gl_InstanceIndex + (gl_VertexIndex & 1) == int(ROWS)) screen.y = min(screen.y, -1.1 * place.y);
    gl_Position = vec4(screen, 0.0, place.y);
}
