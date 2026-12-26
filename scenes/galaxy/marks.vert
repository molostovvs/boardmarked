layout(location = 0) out vec2 across_and_width;

const int STROKES_PER_LETTER = 3, POINTS_ALONG = 33, IN_CORNER = -1;
const int N = 0, SMALL_O = 1, TWO = 2, FOUR = 3, ONE = 4, SEVEN = 5, H = 6, THREE = 7;
const float LETTER_HEIGHT = 0.036, SLANT = 0.24, LOOP_RADIUS = 0.042;

struct Stroke { vec2 from, bend, to; };
struct Letter { int shape; float x; int star; };

const Stroke STROKES[24] = Stroke[](
    Stroke(vec2(0.02, 0.00), vec2(0.10, 0.50), vec2(0.16, 1.00)), Stroke(vec2(0.16, 1.00), vec2(0.30, 0.50), vec2(0.44, 0.00)), Stroke(vec2(0.44, 0.00), vec2(0.50, 0.50), vec2(0.62, 1.06)),
    Stroke(vec2(0.20, 0.95), vec2(0.00, 0.95), vec2(0.04, 0.70)), Stroke(vec2(0.04, 0.70), vec2(0.10, 0.45), vec2(0.25, 0.53)), Stroke(vec2(0.25, 0.53), vec2(0.42, 0.75), vec2(0.20, 0.95)),
    Stroke(vec2(0.06, 0.76), vec2(0.14, 1.08), vec2(0.40, 0.98)), Stroke(vec2(0.40, 0.98), vec2(0.66, 0.70), vec2(0.04, 0.02)), Stroke(vec2(0.04, 0.02), vec2(0.30, 0.12), vec2(0.58, 0.02)),
    Stroke(vec2(0.36, 1.00), vec2(0.20, 0.60), vec2(0.04, 0.36)), Stroke(vec2(0.04, 0.36), vec2(0.30, 0.36), vec2(0.56, 0.42)), Stroke(vec2(0.44, 0.72), vec2(0.40, 0.30), vec2(0.34, -0.08)),
    Stroke(vec2(0.10, 0.74), vec2(0.25, 0.86), vec2(0.32, 1.00)), Stroke(vec2(0.32, 1.00), vec2(0.29, 0.60), vec2(0.27, 0.45)), Stroke(vec2(0.27, 0.45), vec2(0.25, 0.20), vec2(0.24, 0.00)),
    Stroke(vec2(0.06, 0.92), vec2(0.30, 1.00), vec2(0.56, 0.96)), Stroke(vec2(0.56, 0.96), vec2(0.34, 0.50), vec2(0.22, 0.00)), Stroke(vec2(0.18, 0.48), vec2(0.30, 0.52), vec2(0.46, 0.50)),
    Stroke(vec2(0.04, 0.00), vec2(0.16, 0.50), vec2(0.24, 1.05)), Stroke(vec2(0.08, 0.25), vec2(0.32, 0.68), vec2(0.38, 0.40)), Stroke(vec2(0.38, 0.40), vec2(0.32, 0.06), vec2(0.50, 0.06)),
    Stroke(vec2(0.08, 0.90), vec2(0.62, 1.20), vec2(0.40, 0.70)), Stroke(vec2(0.40, 0.70), vec2(0.34, 0.56), vec2(0.18, 0.54)), Stroke(vec2(0.18, 0.54), vec2(0.86, 0.50), vec2(0.06, 0.06)));

const int LETTERS = 11, STARS_IN_LOOPS = 2, TICKS = 2;
const int FIRST_STAR = 129, SECOND_STAR = 101, STAR_WITH_TICKS = 174;
const Letter LETTER[LETTERS] = Letter[](
    Letter(N, 0.0, IN_CORNER), Letter(SMALL_O, 0.85, IN_CORNER), Letter(TWO, 1.75, IN_CORNER), Letter(FOUR, 2.45, IN_CORNER), Letter(ONE, 3.15, IN_CORNER), Letter(SEVEN, 3.60, IN_CORNER),
    Letter(FOUR, 5.50, IN_CORNER), Letter(H, 6.25, IN_CORNER),
    Letter(ONE, 0.0, FIRST_STAR), Letter(TWO, 0.0, SECOND_STAR), Letter(THREE, 0.0, STAR_WITH_TICKS));

vec2 on_letter(Letter letter, Stroke stroke, float t) {
    vec2 p = mix(mix(stroke.from, stroke.bend, t), mix(stroke.bend, stroke.to, t), t);
    p = vec2(p.x + letter.x + SLANT * p.y, p.y + 0.05 * sin(3.0 * letter.x)) * LETTER_HEIGHT;
    vec2 corner = vec2(0.09 - iResolution.x / iResolution.y, -0.925);
    return p + (letter.star == IN_CORNER ? corner : foreground_place(letter.star) + vec2(1.25, 0.55) * LOOP_RADIUS);
}

vec2 around_star(int star, float t) {
    float angle = 2.2 + 1.07 * TAU * t;
    return foreground_place(star) + LOOP_RADIUS * (0.92 + 0.16 * t + 0.05 * sin(2.0 * angle + float(star))) * vec2(1.06 * cos(angle), sin(angle));
}

vec2 beside_star(int tick, float t) {
    float away = mix(0.45, 1.15, t) * LOOP_RADIUS;
    return foreground_place(STAR_WITH_TICKS) + (tick == 0 ? vec2(-away, 0.05 * away) : vec2(0.04 * away, away));
}

vec2 on_mark(float t) {
    int stroke = gl_InstanceIndex;
    if (stroke < LETTERS * STROKES_PER_LETTER) {
        Letter letter = LETTER[stroke / STROKES_PER_LETTER];
        return on_letter(letter, STROKES[letter.shape * STROKES_PER_LETTER + stroke % STROKES_PER_LETTER], t);
    }
    stroke -= LETTERS * STROKES_PER_LETTER;
    if (stroke < STARS_IN_LOOPS) return around_star(stroke == 0 ? FIRST_STAR : SECOND_STAR, t);
    return beside_star(stroke - STARS_IN_LOOPS, t);
}

void main() {
    float t = float(gl_VertexIndex >> 1) / float(POINTS_ALONG - 1), side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    if (iLight <= 0.0) { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec2 p = on_mark(t), along = normalize(on_mark(t + 0.01) - on_mark(t - 0.01));
    float pen = (0.85 + 0.45 * abs(along.y)) * max(iResolution.y / 1440.0, 0.7), reach = pen + 1.0;
    p += vec2(-along.y, along.x) * side * reach * 2.0 / iResolution.y;
    across_and_width = vec2(side * reach, pen);
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
