#include "tree.glsl"

const int STROKES_PER_INSTANCE = 96, CORNER[6] = int[](0, 1, 2, 2, 1, 3);
int stroke = gl_InstanceIndex * STROKES_PER_INSTANCE + gl_VertexIndex / 6, corner_number = CORNER[gl_VertexIndex % 6];

layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 look;
layout(location = 2) flat out ivec2 kind;

const int TRUNK = 0, TWIG = 1, SNOW = 2, MOUND = 3;

struct Stand { int trees; int boughs; int twigs; int snow; float twig_length; float twig_width; float snow_size; };

float mist_before(vec3 where) {
    float thickness = where.z / 70.0 * (0.55 + 0.095 * where.y) + 0.35 * exp(-where.y / 1.2) * smoothstep(20.0, 80.0, where.z);
    return 1.0 - exp(-thickness);
}

bool forest_stands() { return iFrame > 0; }
void leave_out() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }

void draw_stroke(Stand stand, Tree tree, int number) {
    int parts = stand.twigs + stand.snow, bough_number = number / parts, part = number % parts;
    Bough bough = bough_of(tree, bough_number, stand.boughs);
    vec4 chance = random(uvec2(stroke, tree.seed)), more = random(uvec2(stroke, tree.seed + 7919));
    vec2 corner = vec2(corner_number & 1, corner_number >> 1) * 2.0 - 1.0;
    float scale = pow(tree.height / 18.0, 0.7);
    vec3 from, to;
    float fits = min(1.0, bough.reach / (1.9 * stand.twig_length * scale));
    float half_width, tone;
    kind = ivec2(TWIG, int(chance.x * 65535.0));

    if (bough_number == 0 && part == 0) {
        kind.x = TRUNK;
        from = vec3(tree.foot.x, 0.0, tree.foot.y);
        to = from + vec3(0.0, tree.height * 0.97, 0.0);
        half_width = 0.0085 * tree.height;
        tone = 0.0;
    } else if (part < stand.twigs) {
        float along = 0.06 + 0.94 * sqrt((float(part) + chance.x) / float(stand.twigs)), across = chance.y * 2.0 - 1.0;
        from = on_bough(bough, along, across);
        vec2 sideways = vec2(-bough.way.y, bough.way.x) * across;
        vec3 way = vec3(bough.way * (0.30 + 0.75 * along) + sideways * 0.55, 0.0).xzy - vec3(0.0, 1.0 - 0.55 * bough.up - 0.35 * along * along, 0.0);
        to = from + normalize(way) * stand.twig_length * scale * (0.45 + 0.9 * chance.z) * (1.05 - 0.45 * along) * fits;
        half_width = stand.twig_width * scale * mix(0.5, 1.0, fits) * (0.7 + 0.6 * chance.w);
        tone = 0.05 + 0.16 * along * more.x;
    } else {
        kind.x = SNOW;
        float along = 0.10 + 0.88 * (float(part - stand.twigs) + chance.x) / float(stand.snow), across = 0.85 * (chance.y * 2.0 - 1.0);
        float size = stand.snow_size * scale * (0.45 + 0.9 * chance.z * chance.z) * (1.1 - 0.5 * along) * fits;
        vec3 middle = on_bough(bough, along, across) + vec3(0.0, 0.10 * size, 0.0);
        vec3 before = on_bough(bough, along - 0.05, across), after = on_bough(bough, along + 0.05, across);
        vec3 way = normalize(after - before);
        from = middle - way * size;
        to = middle + way * size;
        half_width = size * (0.36 + 0.16 * chance.w);
        tone = 0.72 + 0.28 * more.x;
        if (bough_number == stand.boughs - 1 && part == parts - 1) {
            kind.x = MOUND;
            from = vec3(tree.foot.x - 0.12 * tree.height, 0.0, tree.foot.y);
            to = from + vec3(0.24 * tree.height, 0.0, 0.0);
            half_width = max(0.020 * tree.height, 0.16);
        }
    }

    vec2 a = to_screen(from), b = to_screen(to), direction = b - a;
    float thinnest = 0.7 * 2.0 / iResolution.y;
    float screen_half_width = half_width * FOCAL_LENGTH / tree.foot.y;
    float half_strip = max(screen_half_width, thinnest);
    if (kind.x == SNOW && length(direction) < screen_half_width * 2.2) direction = vec2(screen_half_width * 2.2, 0.0);
    vec2 middle = 0.5 * (a + b);
    vec2 forward = length(direction) > 0.0001 ? normalize(direction) : vec2(1.0, 0.0);
    if (kind.x == SNOW && forward.x < 0.0) { forward = -forward; }
    vec2 up = vec2(-forward.y, forward.x);
    float half_length = 0.5 * length(direction) + (kind.x == SNOW ? 0.0 : 0.3 * half_strip);
    vec2 p = middle + forward * corner.x * half_length + up * corner.y * half_strip;

    place = corner;
    look = vec4(tone, mist_before(0.5 * (from + to)), screen_half_width / half_strip, half_strip * 0.5 * iResolution.y);
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
