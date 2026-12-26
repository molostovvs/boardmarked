layout(location = 0) out vec2 pixels_along_across;
layout(location = 1) flat out vec3 length_width_kind;

const float ARROW = 0.040;
const int FULL = 0, DASH_DOT = 1, ARROW_HEAD = 2;

const int LINES = 26;
const int POINTS_OF_A_SIGN = 13;
const int SIGNS = 14;
const vec2 END = vec2(-1.0);
const vec2 SIGN[SIGNS * POINTS_OF_A_SIGN] = vec2[](
    vec2(2.0, 6.0), vec2(0.8, 5.6), vec2(0.1, 4.2), vec2(0.1, 1.8), vec2(0.8, 0.4), vec2(2.0, 0.0), vec2(3.2, 0.4),
        vec2(3.9, 1.8), vec2(3.9, 4.2), vec2(3.2, 5.6), vec2(2.0, 6.0), END, END,
    vec2(0.8, 4.4), vec2(2.6, 6.0), vec2(2.6, 0.0), END, END, END, END, END, END, END, END, END, END,
    vec2(0.2, 4.6), vec2(0.8, 5.6), vec2(2.0, 6.0), vec2(3.3, 5.6), vec2(3.8, 4.5), vec2(3.4, 3.3), vec2(0.0, 0.0),
        vec2(4.0, 0.0), END, END, END, END, END,
    vec2(0.4, 5.4), vec2(1.8, 6.0), vec2(3.3, 5.5), vec2(3.6, 4.5), vec2(3.1, 3.5), vec2(1.6, 3.1), vec2(3.3, 2.7),
        vec2(3.9, 1.6), vec2(3.4, 0.5), vec2(1.9, 0.0), vec2(0.2, 0.6), END, END,
    vec2(3.0, 0.0), vec2(3.0, 6.0), vec2(0.0, 1.6), vec2(4.0, 1.6), END, END, END, END, END, END, END, END, END,
    vec2(3.6, 6.0), vec2(0.7, 6.0), vec2(0.4, 3.3), vec2(1.8, 3.8), vec2(3.4, 3.3), vec2(3.9, 1.9), vec2(3.3, 0.5),
        vec2(1.8, 0.0), vec2(0.2, 0.6), END, END, END, END,
    vec2(3.2, 6.0), vec2(1.4, 4.7), vec2(0.2, 2.6), vec2(0.3, 1.0), vec2(1.2, 0.1), vec2(2.7, 0.1), vec2(3.8, 1.1),
        vec2(3.7, 2.6), vec2(2.6, 3.5), vec2(1.3, 3.3), vec2(0.2, 2.2), END, END,
    vec2(0.0, 6.0), vec2(4.0, 6.0), vec2(1.4, 0.0), END, END, END, END, END, END, END, END, END, END,
    vec2(2.0, 3.2), vec2(0.6, 3.9), vec2(0.6, 5.3), vec2(2.0, 6.0), vec2(3.4, 5.3), vec2(3.4, 3.9), vec2(2.0, 3.2),
        vec2(0.2, 2.2), vec2(0.3, 0.6), vec2(2.0, 0.0), vec2(3.7, 0.6), vec2(3.8, 2.2), vec2(2.0, 3.2),
    vec2(0.8, 0.0), vec2(2.6, 1.3), vec2(3.8, 3.4), vec2(3.7, 5.0), vec2(2.8, 5.9), vec2(1.3, 5.9), vec2(0.2, 4.9),
        vec2(0.3, 3.4), vec2(1.4, 2.5), vec2(2.7, 2.7), vec2(3.8, 3.8), END, END,
    vec2(0.3, 4.0), vec2(3.5, 4.0), vec2(0.0, 0.0), vec2(3.7, 0.0), END, END, END, END, END, END, END, END, END,
    vec2(0.2, 0.0), vec2(4.6, 6.0), vec2(3.4, 5.0), vec2(2.4, 5.2), vec2(1.0, 4.4), vec2(0.5, 3.0), vec2(1.0, 1.6),
        vec2(2.4, 0.8), vec2(3.8, 1.6), vec2(4.3, 3.0), vec2(3.8, 4.4), vec2(2.4, 5.2), END,
    vec2(0.6, 6.0), vec2(0.0, 5.3), vec2(0.6, 4.6), vec2(1.2, 5.3), vec2(0.6, 6.0), END, END, END, END, END, END, END,
        END,
    vec2(0.4, 3.7), vec2(3.8, 3.7), END, vec2(0.4, 2.0), vec2(3.8, 2.0), END, END, END, END, END, END, END, END);
const int Z = 10, DIAMETER = 11, DEGREE = 12, EQUALS = 13;

const int LETTERS = 21;
struct Label { vec2 place; int first; };
const int LABELS = 6;
const Label LABEL[LABELS] = Label[](Label(vec2(-1.27, 0.015), 0), Label(vec2(-1.33, 0.62), 4), Label(vec2(0.34, 0.76), 8),
    Label(vec2(-0.075, -0.225), 12), Label(vec2(1.02, -0.935), 16), Label(vec2(0.02, 0.335), 18));
const int LETTER[LETTERS] = int[](Z, EQUALS, 8, 0, Z, EQUALS, 7, 5, Z, EQUALS, 8, 0, Z, EQUALS, 1, 5, DIAMETER, 9, 6, 0, DEGREE);

void draw(vec2 from, vec2 to, float width_pixels, int kind) {
    float unit = iResolution.y / 1440.0, pixel = world_pixel();
    vec2 along = to - from;
    float size = length(along);
    along /= max(size, 1e-5);
    if (kind == ARROW_HEAD) size = ARROW;
    float reach = kind == ARROW_HEAD ? 0.014 / pixel : 0.5 * width_pixels * unit + 1.0;
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    pixels_along_across = vec2(mix(-1.0, size / pixel + 1.0, corner.x), (corner.y * 2.0 - 1.0) * reach);
    length_width_kind = vec3(size / pixel, width_pixels * unit, float(kind));
    vec2 place = from + (along * pixels_along_across.x + vec2(-along.y, along.x) * pixels_along_across.y) * pixel;
    gl_Position = vec4(to_clip(place), 0.0, 1.0);
}

void draw_letter_stroke(int stroke) {
    int letter = stroke / (POINTS_OF_A_SIGN - 1), point = stroke % (POINTS_OF_A_SIGN - 1);
    int label = 0;
    while (label + 1 < LABELS && LABEL[label + 1].first <= letter) label++;
    int first = LETTER[letter] * POINTS_OF_A_SIGN + point;
    vec2 from = SIGN[first], to = SIGN[first + 1];
    if (to == END || from == END) return;
    float advance = float(letter - LABEL[label].first) * 5.6;
    const float HEIGHT = 0.055, SLANT = 0.26;
    from.x += advance + SLANT * from.y;
    to.x += advance + SLANT * to.y;
    draw(LABEL[label].place + from * HEIGHT / 6.0, LABEL[label].place + to * HEIGHT / 6.0, 1.7, FULL);
}

void draw_axis(vec2 from, vec2 to, float beyond) {
    vec2 along = normalize(to - from);
    draw(from - along * beyond, to + along * beyond, 1.0, DASH_DOT);
}

const vec2 ON_THE_RIM = BALANCE + 0.90 * vec2(-0.7071068, -0.7071068);

void draw_line(int line) {
    vec2 escapement = vec2(cos(LINE_OF_ESCAPEMENT), sin(LINE_OF_ESCAPEMENT)), aside = vec2(-escapement.y, escapement.x);
    if (line == 0) draw_axis(PLACE[BARREL], PLACE[CENTER], 0.45);
    else if (line == 1) draw_axis(PLACE[CENTER], PLACE[THIRD], 0.45);
    else if (line == 2) draw_axis(PLACE[THIRD], PLACE[FOURTH], 0.3);
    else if (line == 3) draw_axis(PLACE[FOURTH], PLACE[ESCAPE], 0.80);
    else if (line == 4) draw_axis(PLACE[ESCAPE], BALANCE, 1.12);
    else if (line == 5) draw_axis(PLACE[CENTER] - vec2(1.0, 0.0), PLACE[CENTER] + vec2(1.0, 0.0), 0.3);
    else if (line == 6) draw_axis(PLACE[CENTER] - vec2(0.0, 1.0), PLACE[CENTER] + vec2(0.0, 1.0), 0.3);
    else if (line == 7) draw_axis(BALANCE - aside, BALANCE + aside, 0.12);
    else if (line == 8) draw_axis(PALLETS - aside * 0.36, PALLETS + aside * 0.36, 0.08);
    else if (line == 9) draw(PLACE[ESCAPE], PLACE[ESCAPE] + 0.70 * vec2(1.0, 0.0), 0.9, FULL);
    else if (line == 10) draw(PLACE[ESCAPE], PLACE[ESCAPE] + 0.70 * vec2(0.5, -0.8660254), 0.9, FULL);
    else if (line == 11) draw(vec2(1.00, -0.950), vec2(1.15, -0.950), 0.9, FULL);
    else if (line == 12) draw(vec2(1.00, -0.950), ON_THE_RIM, 0.9, FULL);
    else if (line == 13) draw(ON_THE_RIM, vec2(1.00, -0.950), 0.0, ARROW_HEAD);
    else if (line < LINES) {
        const float RADIUS = 0.40, STEP = PI / 36.0;
        float from = -float(line - 14) * STEP;
        vec2 start = vec2(cos(from), sin(from)), end = vec2(cos(from - STEP), sin(from - STEP));
        draw(PLACE[ESCAPE] + RADIUS * start, PLACE[ESCAPE] + RADIUS * end, 0.9, FULL);
    }
}

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (iLight == 0.0) return;
    if (gl_InstanceIndex < LINES) draw_line(gl_InstanceIndex);
    else if (gl_InstanceIndex - LINES < LETTERS * (POINTS_OF_A_SIGN - 1)) draw_letter_stroke(gl_InstanceIndex - LINES);
}
