layout(location = 0) out vec4 ink;
layout(location = 1) out vec2 across;

const int PIECES_OF_A_COLUMN = 10;
const int ROWS_OF_A_TOKEN = COLUMNS_AHEAD + 2;
const int UNLABELED = 255;
const float STIFFNESS = 0.42;
const float BLUR = 0.65, WIDEST_BLUR_PIXELS = 5.0, SOFT_EDGE = 0.3;

vec4 number_at(int row) { return texelFetch(iChannel0, ivec2(gl_InstanceIndex, token_now() * ROWS_OF_A_TOKEN + row), 0); }

vec2 heights_at(int column) {
    if (column <= 0) return vec2(0.0);
    vec4 bytes = number_at(column);
    return vec2(height_from(bytes.xy), height_from(bytes.zw));
}

float choice_in_this_frame() {
    float frame = iTimeDelta / SECONDS_OF_A_TOKEN;
    return choice_at(part_of_token() + 0.5 * frame) - choice_at(part_of_token() - 0.5 * frame);
}

float between(vec4 heights, float along) {
    float start = STIFFNESS * (heights.z - heights.x), end = STIFFNESS * (heights.w - heights.y);
    float squared = along * along, cubed = squared * along;
    return (2.0 * cubed - 3.0 * squared + 1.0) * heights.y + (cubed - 2.0 * squared + along) * start
         + (3.0 * squared - 2.0 * cubed) * heights.z + (cubed - squared) * end;
}

float gap_for_word(vec2 pixel, int column) {
    if (column > LABELED_COLUMNS) return 1.0;
    int number = column == 0 ? 0 : int(number_at(ROWS_OF_A_TOKEN - 1)[column - 1] * 255.0 + 0.5);
    if (number == UNLABELED) return 1.0;
    Label label = label_from(iChannel1, token_now(), number);
    float size = mix(label.sizes.x, label.sizes.y, choice());
    if (size <= 0.0) return 1.0;
    vec2 middle = place_ahead(float(column), mix(label.heights.x, label.heights.y, choice()));
    vec2 from_word = abs(pixel - middle) / (em() * size);
    float outside = length(vec2(max(from_word.x - 0.5 * label.width, 0.0), 0.75 * from_word.y));
    return 1.0 - presence(label, size) * smoothstep(2.6 * ROOM_BESIDE_A_WORD, ROOM_BESIDE_A_WORD, outside);
}

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    vec4 thread = number_at(0);
    float seen = mix(thread.y, thread.z, smoothstep(0.32, thread.y > thread.z ? 0.75 : 0.92, part_of_token()));
    if (thread.a == 0.0 || seen <= 0.0) return;
    int piece = gl_VertexIndex >> 1;
    int column = min(piece / PIECES_OF_A_COLUMN, COLUMNS_AHEAD - 1);
    float along = float(piece - column * PIECES_OF_A_COLUMN) / float(PIECES_OF_A_COLUMN);
    mat4x2 columns = mat4x2(heights_at(column - 1), heights_at(column), heights_at(column + 1), heights_at(min(column + 2, COLUMNS_AHEAD)));
    vec4 before = transpose(columns)[0], after = transpose(columns)[1], heights = mix(before, after, choice());
    vec2 pixel = place_ahead(float(column) + along, between(heights, along));
    float later = along + 0.02;
    vec2 next = place_ahead(float(column) + later, between(heights, later));
    vec2 direction = normalize(next - pixel);

    float columns_from_now = float(column) + along - part_of_token();
    float distance_ahead = clamp(columns_from_now / 9.0, 0.0, 1.0);
    float gap = gap_for_word(pixel, along < 0.5 ? column : column + 1);
    vec3 hue = mix(mix(param_color, fresh_thread(), exp(-max(columns_from_now, 0.0))), param_color * vec3(0.88, 0.66, 0.56), distance_ahead);
    vec3 pigment = mix(mix(param_color, fresh_thread(), exp(-max(columns_from_now, 0.0))), mix(param_color, param_past, 0.45), distance_ahead);
    float strength = param_threads * mix(mix(0.42, 0.35, distance_ahead), mix(0.34, 0.20, distance_ahead), iLight);
    strength *= (0.35 + 0.95 * thread.x * thread.x) * min(line_width() + 0.15, 1.2);
    strength *= 1.0 - line_takes_over() * step(columns_from_now, 0.0);
    ink = vec4(mix(hue, pigment, iLight), min(strength * seen * gap, 1.0));

    float way = abs(between(after, along) - between(before, along)) * choice_in_this_frame() * widening(columns_from_now) * FAN_IN_UNITS * unit_of_height();
    float still_width = 0.55 * line_width(), half_width = still_width + min(BLUR * way, WIDEST_BLUR_PIXELS);
    ink.a *= (still_width + SOFT_EDGE) / (half_width + SOFT_EDGE);
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0, reach = half_width + 0.7;
    across = vec2(side * reach, half_width);
    float bundled = (thread.x - 0.5) * 3.0 * line_width();
    gl_Position = on_screen(pixel + vec2(0.0, bundled) + vec2(-direction.y, direction.x) * side * reach);
}
