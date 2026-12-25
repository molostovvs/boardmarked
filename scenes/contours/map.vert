layout(location = 0) out float height;
layout(location = 1) out vec2 climb_per_pixel;
layout(location = 2) out vec2 place;

const float TAU = 6.2831853, GOLDEN_ANGLE = 2.3999632, LOOP_SECONDS = 2400.0;
const float COLUMNS = 288.0, ROWS = 120.0;
const int WAVES = 18;

void main() {
    int column = gl_VertexIndex >> 1, row = gl_InstanceIndex + (gl_VertexIndex & 1);
    place = vec2(column, row) / vec2(COLUMNS, ROWS) * 2.0 - 1.0;
    vec2 p = place * vec2(iResolution.x / iResolution.y, 1.0);
    float loop_angle = iTime / LOOP_SECONDS * TAU;

    float sum = 0.0, power = 0.0;
    vec2 climb = vec2(0.0);
    for (int i = 0; i < WAVES; i++) {
        float n = float(i), direction = n * GOLDEN_ANGLE, frequency = 1.5 * pow(1.13, n), amplitude = pow(frequency, -1.7);
        vec2 wave = vec2(cos(direction), sin(direction)) * frequency;
        float whole_turns = float(1 + (i * 7) % 5) * (i % 2 == 0 ? 1.0 : -1.0);
        float phase = dot(wave, p) + whole_turns * loop_angle + n * n * 1.7;
        sum += amplitude * sin(phase);
        climb += amplitude * cos(phase) * wave;
        power += amplitude * amplitude;
    }
    float to_unit_power = 1.0 / sqrt(power);
    height = sum * to_unit_power;
    climb_per_pixel = climb * to_unit_power * 2.0 / iResolution.y;
    gl_Position = vec4(place, 0.0, 1.0);
}
