layout(location = 0) out vec3 dye;
layout(location = 1) out vec2 from_middle_and_half_width;
layout(location = 2) out vec3 strength_shadow_and_clearness;
layout(location = 3) out vec3 sheen_twist_and_light;

const int CLOTHS_IN_A_LOOP = 6, FIRST_COLUMN_OF_ENDS = 112, FIRST_COLUMN_OF_ROWS = 115, FEWEST_DOUBLINGS = 4, UNDER = 0, STRAIGHT = 1, OVER = 2, IN_A_SHEET_THAT_TURNS_OVER = 4;
const float NETWORK_LENGTH = 5.0;
const float PIECES = 30.0, STEP = 0.2 / PIECES;
const float HEIGHT_OF_ARCH = 0.6, DEPTH_BELOW = 0.36, HALF_WIDTH = 0.42, THINNEST = 0.55, SHADOW_REACH = 3.2;
const float TWISTS_BETWEEN_NEIGHBOURS = 0.05, TWISTS_FROM_THREAD_TO_THREAD = 0.444;
const float SHARPNESS_OF_SHEEN = 14.0, LIGHT_BELOW_THE_CLOTH = 0.45, PIXELS_INTO_THE_NEXT_ROW = 0.75;
const float NETWORKS_IN_A_LOOP = float(2 * CLOTHS_IN_A_LOOP), NETWORKS_BEFORE_THE_LOOP = 2.0;

int threads() { return 1 << param_doublings; }
int rows_of_network() { return param_doublings * (param_doublings + 1) / 2 + 1; }
float passed_by() { return (NETWORKS_BEFORE_THE_LOOP + iTime / LOOP_SECONDS * NETWORKS_IN_A_LOOP) * NETWORK_LENGTH; }

vec4 numbers_at(int column, int row) { return floor(texelFetch(iChannel0, ivec2(column, row), 0) * 255.0 + 0.5); }

int row_at(float place) {
    float networks = floor(place);
    int part = int((place - networks) * float(textureSize(iChannel0, 0).y));
    return int(networks) * rows_of_network() + int(numbers_at(FIRST_COLUMN_OF_ROWS + param_doublings - FEWEST_DOUBLINGS, part).r);
}

struct Way { float from, to; int side; bool turns_over; };
struct Course { float across, lift; };

Way next_to(Way way) { return Way(way.from + 1.0, way.to + (way.turns_over && way.side != STRAIGHT ? -1.0 : 1.0), way.side, way.turns_over); }

Course course_of(Way way, float progress) {
    float turn = 0.5 * TAU * smoothstep(0.03, 0.97, progress), wires = float(threads());
    float half_way = 0.5 * (way.to - way.from) / wires;
    return Course((0.5 * (way.from + way.to) + 0.5) / wires - 0.5 - half_way * cos(turn), (way.side == UNDER ? DEPTH_BELOW : HEIGHT_OF_ARCH) * half_way * sin(turn));
}

float away_from_ends(float progress, float reach) { return smoothstep(0.0, reach, progress) * smoothstep(0.0, reach, 1.0 - progress); }

vec3 dyed(float number) {
    vec3 undyed = mix(vec3(0.82, 0.77, 0.71), vec3(0.88, 0.82, 0.71), iLight);
    return number < 0.5 ? mix(param_low, undyed, smoothstep(0.0, 0.5, number)) : mix(undyed, param_high, smoothstep(0.5, 1.0, number));
}

void hide() {
    dye = vec3(0.0);
    strength_shadow_and_clearness = sheen_twist_and_light = vec3(0.0);
    from_middle_and_half_width = vec2(0.0);
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}

void main() {
    int wires = threads(), in_row = wires + wires / 2, place = gl_InstanceIndex % in_row;
    float moved = passed_by();
    int row = row_at((LAST_SEEN + moved) / NETWORK_LENGTH) - gl_InstanceIndex / in_row;
    if (row < row_at((FIRST_SEEN + moved) / NETWORK_LENGTH)) { hide(); return; }

    int column = wires - (1 << FEWEST_DOUBLINGS), row_in_table = row % (2 * CLOTHS_IN_A_LOOP * rows_of_network());
    bool lies_on_top = place >= wires;
    vec4 thread = numbers_at(column + (lies_on_top ? place - wires / 2 : place), row_in_table);
    Way way = Way(thread.g, thread.b, int(thread.a) % IN_A_SHEET_THAT_TURNS_OVER, int(thread.a) >= IN_A_SHEET_THAT_TURNS_OVER);
    if (lies_on_top && way.side != OVER) { hide(); return; }
    bool is_shadow = !lies_on_top && way.side == OVER;

    vec4 ends = numbers_at(FIRST_COLUMN_OF_ENDS + param_doublings - FEWEST_DOUBLINGS, row % rows_of_network());
    vec2 span = (float(row / rows_of_network()) + (ends.rb * 256.0 + ends.ga) / 65535.0) * NETWORK_LENGTH - moved;
    float edge = (gl_VertexIndex & 1) == 0 ? -1.0 : 1.0, progress = float(gl_VertexIndex >> 1) / PIECES;
    float to_inside = progress > 0.5 ? -STEP : STEP;
    Course course = course_of(way, progress), course_inside = course_of(way, progress + to_inside);
    float along = mix(span.x, span.y, progress), along_inside = along + to_inside * (span.y - span.x);
    float height = is_shadow ? 0.0 : 1.0;
    Point here = seen_on_cloth(along, course.across, height * course.lift), inside = seen_on_cloth(along_inside, course_inside.across, height * course_inside.lift);
    Course course_beside = course_of(next_to(way), progress);
    Point beside = seen_on_cloth(along, course_beside.across, height * course_beside.lift);

    vec2 direction = normalize(inside.pixel - here.pixel) * sign(to_inside), sideways = vec2(-direction.y, direction.x);
    float half_width = HALF_WIDTH * here.pixels_in_width / float(wires);
    float to_neighbour = abs(dot(beside.pixel - here.pixel, sideways));
    float in_the_sheet = way.side == STRAIGHT ? 1.0 : 1.0 - away_from_ends(progress, 0.25);
    half_width = mix(half_width, min(half_width, 0.55 * to_neighbour), in_the_sheet);
    float strength = min(half_width / THINNEST, 1.0);
    half_width = max(half_width, THINNEST);
    if (is_shadow) {
        strength *= clear_air(along) * min(to_neighbour * float(wires) / here.pixels_in_width, 1.0);
        half_width *= SHADOW_REACH;
        vec2 chord = normalize(seen_on_cloth(span.y, course_of(way, 1.0).across, 0.0).pixel - seen_on_cloth(span.x, course_of(way, 0.0).across, 0.0).pixel);
        sideways = vec2(-chord.y, chord.x);
        strength *= away_from_ends(progress, 0.3);
    }
    float reach = half_width + 1.0, past_the_end = PIXELS_INTO_THE_NEXT_ROW * (step(1.0, progress) - step(progress, 0.0));

    float twists = TWISTS_BETWEEN_NEIGHBOURS * float(wires);
    vec3 fibre = normalize(inside.world - here.world);
    float along_light = dot(fibre, normalize(vec3(-0.5, 1.0, 0.3)));
    dye = dyed(thread.r / float(wires - 1));
    from_middle_and_half_width = vec2(edge * reach, half_width);
    strength_shadow_and_clearness = vec3(strength, is_shadow ? 1.0 : 0.0, clear_air(along));
    float lit = way.side == UNDER ? mix(1.0, LIGHT_BELOW_THE_CLOTH, away_from_ends(progress, 0.3)) : 1.0;
    sheen_twist_and_light = vec3(param_sheen * pow(1.0 - along_light * along_light, SHARPNESS_OF_SHEEN), fract(twists * (span.x + moved)) + twists * (along - span.x) + TWISTS_FROM_THREAD_TO_THREAD * thread.r, lit);
    gl_Position = on_screen(here.pixel + sideways * edge * reach + direction * past_the_end);
}
