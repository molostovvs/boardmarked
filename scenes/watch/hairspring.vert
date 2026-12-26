layout(location = 0) out vec2 place;
layout(location = 1) flat out vec3 lamp_now;
layout(location = 2) out float pixels_across;
layout(location = 3) flat out float half_width_pixels;
layout(location = 4) out float share_of_time;

const int PIECES = 899;
const float BAND_PIXELS = 1.7;

struct Coil { float radius; float direction; };

Coil coil_at(float winding, float balance) {
    float turns = TAU * HAIRSPRING_TURNS, growth = HAIRSPRING_OUTSIDE - HAIRSPRING_INSIDE;
    float mean_radius = 0.5 * (HAIRSPRING_INSIDE + HAIRSPRING_OUTSIDE);
    float share_of_length = (HAIRSPRING_INSIDE * winding + 0.5 * growth * winding * winding) / mean_radius;
    float bending = -balance / (turns * mean_radius);
    float radius = 1.0 / (1.0 / (HAIRSPRING_INSIDE + growth * winding) + bending);
    float end = smoothstep(1.0 - 0.75 / HAIRSPRING_TURNS, 1.0, winding);
    return Coil(mix(radius, STUD_RADIUS, end), COCK - turns * (1.0 - winding) + balance * (1.0 - share_of_length));
}

vec2 to_place(Coil coil) { return BALANCE + coil.radius * vec2(cos(coil.direction), sin(coil.direction)); }

void main() {
    float winding = float(gl_VertexIndex >> 1) / float(PIECES), side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float beats = beats_now(), unit = iResolution.y / 1440.0, pixel = world_pixel();
    float whole_swing = too_fast_to_follow();
    float now = mix(balance_angle(beats), SWING, whole_swing);
    float before = mix(balance_angle(beats - FRAMES_IN_A_BLUR * beats_in_a_frame()), -SWING, whole_swing);
    Coil coil = coil_at(winding, now), earlier = coil_at(winding, before);
    float climb = (HAIRSPRING_OUTSIDE - HAIRSPRING_INSIDE) / (TAU * HAIRSPRING_TURNS);
    float moved = (earlier.radius - coil.radius) - climb * (earlier.direction - coil.direction);
    float spacing = climb * TAU;
    moved = clamp(moved, -spacing, spacing);
    float band = max(BAND_PIXELS * unit, 1.2);
    half_width_pixels = 0.5 * (band + abs(moved) / pixel);
    share_of_time = band / (2.0 * half_width_pixels) * smoothstep(0.0, 0.04, winding);
    pixels_across = side * (half_width_pixels + 1.0);
    vec2 outward = vec2(cos(coil.direction), sin(coil.direction));
    place = to_place(coil) + outward * (0.5 * moved + pixels_across * pixel);
    lamp_now = lamp();
    gl_Position = on_screen(place);
}
