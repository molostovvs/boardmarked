const int FIGURES = 16;
const int MOST_WAVES_ACROSS = 40, MOST_WAVES_UP = 14;
const float DAMPING = 0.04;

struct Tone { float half_waves_per_height; int odd_across; int odd_up; };

const Tone TONES[FIGURES] = Tone[](
    Tone(5.4, 0, 0), Tone(7.1, 1, 0), Tone(6.2, 0, 0), Tone(8.1, 1, 1),
    Tone(4.8, 0, 0), Tone(7.7, 1, 1), Tone(6.6, 1, 0), Tone(8.6, 0, 0),
    Tone(5.4, 1, 0), Tone(7.1, 0, 0), Tone(4.2, 1, 1), Tone(8.1, 1, 0),
    Tone(6.6, 0, 0), Tone(7.1, 0, 1), Tone(9.2, 0, 0), Tone(7.7, 0, 1));

float driven_at(int waves, int odd) { return odd == 1 || waves % 4 == 0 ? 1.0 : -1.0; }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    Tone tone = TONES[int(iTime / SECONDS_OF_A_FIGURE) % FIGURES];
    vec2 plate = half_plate(), from_corner = (fragCoord / iResolution.xy * 2.0 - 1.0) * vec2(aspect(), 1.0) + plate;
    float tone_squared = pow(0.5 * PI * tone.half_waves_per_height, 4.0);

    float height = 0.0, mean_square = 0.0;
    vec2 slope = vec2(0.0);
    for (int i = tone.odd_across; i < MOST_WAVES_ACROSS; i += 2) {
        float kx = float(i) * 0.5 * PI / plate.x, cos_x = cos(kx * from_corner.x), sin_x = sin(kx * from_corner.x);
        for (int j = tone.odd_up; j < MOST_WAVES_UP; j += 2) {
            float ky = float(j) * 0.5 * PI, cos_y = cos(ky * from_corner.y / plate.y), sin_y = sin(ky * from_corner.y / plate.y);
            ky /= plate.y;
            float stiffness = kx * kx + ky * ky, off_resonance = stiffness * stiffness - tone_squared;
            float response = driven_at(i, tone.odd_across) * driven_at(j, tone.odd_up) * (i == 0 ? 1.0 : 2.0) * (j == 0 ? 1.0 : 2.0)
                * sign(off_resonance) / length(vec2(off_resonance, DAMPING * tone_squared));
            height += response * cos_x * cos_y;
            slope -= response * vec2(kx * sin_x * cos_y, ky * cos_x * sin_y);
            mean_square += response * response * (i == 0 ? 1.0 : 0.5) * (j == 0 ? 1.0 : 0.5);
        }
    }
    fragColor = vec4(vec3(height, slope) / sqrt(mean_square), loudness());
}
