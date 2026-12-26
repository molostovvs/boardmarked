layout(location = 0) out vec3 dye;
layout(location = 1) out vec2 from_middle_and_half_width;
layout(location = 2) out vec2 strength_and_crossing;
layout(location = 3) out vec2 sheen_and_twist;

const int UPPER_FALLS = 0, LOWER_FALLS = 1, LOWER_RISES = 2, UPPER_RISES = 3;
const float PIECES = 16.0, PIECES_OF_SHADOW = 9.0, STRAIGHT_END = 0.05, NEARNESS_THAT_BENDS = 0.014, SLOW_TOUCH = 0.8, CLOSEST_THAT_LIES_BELOW = 3.0;
const float WIRES_TO_TURN_BACK = 0.15, WIRES_TO_SEPARATE = 0.8;
const int LOWER_THREADS = 0, SHADOWS = 1, UPPER_THREADS = 2;
const float SHARPNESS_OF_SHEEN = 14.0, TWISTS_ALONG = 0.042, TWISTS_FROM_WIRE_TO_WIRE = 0.444;
const vec3 BETWEEN_LAMP_AND_EYE = vec3(0.10, -0.42, 1.0);
const float HALF_WIDTH = 0.37, HALF_WIDTH_OF_SATIN = 0.60, HALF_WIDTH_WITHOUT_GAPS = 0.56, SHADOW_REACH = 0.5, CAST_SHADOW_REACH = 3.0, SHADOW_FALLS = 0.9;

float gradual(float x) { return x * x * x * (x * (x * 6.0 - 15.0) + 10.0); }

void hide() {
    dye = vec3(0.0);
    from_middle_and_half_width = strength_and_crossing = sheen_and_twist = vec2(0.0);
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
}

struct Half { int upper, lower; float from, to; bool right, above, falls, in_sheet; };
struct Course { float across, slope; };

float wires_to_middle(Half part) { return max(0.5 * float(part.lower - part.upper), 0.5); }

float steepness(float x) { return 30.0 * x * x * (1.0 - x) * (1.0 - x); }

Course course_of(Half part, float closest, float progress) {
    float turn = clamp(((part.right ? 0.5 + 0.5 * progress : 0.5 * progress) - STRAIGHT_END) / (1.0 - 2.0 * STRAIGHT_END), 0.0, 1.0);
    float side = 1.0 - 2.0 * gradual(turn), wide = sqrt(1.0 + closest * closest);
    float distance_from_middle = sqrt(side * side + closest * closest);
    float side_slope = -2.0 * steepness(turn) / (1.0 - 2.0 * STRAIGHT_END) / (2.0 * (part.to - part.from));
    float upwards = 0.5 * float(part.lower - part.upper) / float(threads()) * (part.above ? -1.0 : 1.0);
    float middle = 0.5 * float(part.lower + part.upper + 1) / float(threads());
    float touching = smoothstep(2.0 * WIRES_TO_TURN_BACK, 0.0, closest * wires_to_middle(part));
    float blunt_side = side + (part.right ? -1.0 : 1.0) * touching * WIRES_TO_TURN_BACK / wires_to_middle(part);
    float bend = blunt_side == 0.0 ? 0.0 : blunt_side / sqrt(blunt_side * blunt_side + closest * closest);
    return Course(middle + upwards * distance_from_middle / wide, upwards * bend * side_slope / wide);
}

float tilt(float along, float across) {
    float folds = 0.55 * sin(TAU * (1.35 * along + 0.35 * across) + whole_turns(9.0)) + 0.35 * sin(TAU * (2.6 * along - 0.5 * across + 0.3) - whole_turns(7.0));
    float satin = 5.0 * (along - 0.955 + 0.10 * (across - 0.5)) + 0.12 * sin(whole_turns(11.0) + 4.0 * across);
    return mix(folds, satin, smoothstep(NETWORK_END - 0.10, NETWORK_END + 0.05, along));
}

vec3 dyed(float number) {
    vec3 undyed = mix(vec3(0.82, 0.77, 0.71), vec3(0.90, 0.87, 0.79), iLight);
    return number < 0.5 ? mix(param_low, undyed, smoothstep(0.0, 0.5, number)) : mix(undyed, param_high, smoothstep(0.5, 1.0, number));
}

void draw_thread(Half part, float number, float closest, int role) {
    float edge = (gl_VertexIndex & 1) == 0 ? -1.0 : 1.0, along_strip = float(gl_VertexIndex >> 1) / (role == SHADOWS ? PIECES_OF_SHADOW : PIECES);
    float from_crossing = pow(part.right ? along_strip : 1.0 - along_strip, 1.5), progress = part.right ? from_crossing : 1.0 - from_crossing;
    float along = mix(part.from, part.to, progress);
    Course course = course_of(part, closest, progress);
    float across = course.across;
    vec2 here = on_cloth(along, across), wire = (on_cloth(along + 0.001, across) - on_cloth(along - 0.001, across)) / 0.002;
    vec2 over_all_wires = on_cloth(along, 1.0) - on_cloth(along, 0.0);
    vec2 rest = normalize(wire), direction = normalize(wire + over_all_wires * course.slope);
    float pitch = length(over_all_wires) / float(threads());
    float crossing = 1.0 - pow(max(dot(direction, rest), 0.0), 2.0);
    float wires_apart = closest * wires_to_middle(part);
    float dive = part.right ? smoothstep(0.05, 0.4, wires_apart) : smoothstep(WIRES_TO_SEPARATE, 2.0 * WIRES_TO_SEPARATE, wires_apart);
    float strength_on_top = part.falls ? smoothstep(CLOSEST_THAT_LIES_BELOW, 0.6, closest) * (1.0 - dive * smoothstep(0.35, 0.0, from_crossing)) : 0.0;
    float strength = role == LOWER_THREADS ? smoothstep(1.0, 0.7, strength_on_top) : strength_on_top;

    float half_width = mix(HALF_WIDTH, HALF_WIDTH_OF_SATIN, smoothstep(NETWORK_END - 0.05, 1.0, along));
    if (part.in_sheet) half_width = min(half_width, HALF_WIDTH_WITHOUT_GAPS * dot(direction, rest));
    half_width *= pitch * abs(rest.x) * short_side();
    float reach = half_width * (1.0 + (role == SHADOWS ? CAST_SHADOW_REACH : SHADOW_REACH) * smoothstep(0.0, 0.01, crossing)) + 1.0;
    if (role == SHADOWS && crossing == 0.0) reach = 0.0;
    float turned_back = smoothstep(0.02, 0.3, wires_apart) * smoothstep(0.3, 0.0, from_crossing);
    vec3 fibre = normalize(vec3(normalize(wire + over_all_wires * course.slope * (1.0 - turned_back)), tilt(along, across)));
    float along_light = dot(fibre, normalize(BETWEEN_LAMP_AND_EYE));
    float sheen = param_sheen * pow(1.0 - along_light * along_light, SHARPNESS_OF_SHEEN);

    dye = dyed(number);
    from_middle_and_half_width = vec2(edge * reach, half_width);
    strength_and_crossing = vec2(strength, crossing * smoothstep(0.0, 0.35, from_crossing));
    sheen_and_twist = vec2(sheen, float(threads()) * (TWISTS_ALONG * along * cloth_length() + TWISTS_FROM_WIRE_TO_WIRE * across));
    float fills_the_kink = from_crossing > 0.0 ? 0.0 : 0.6 * half_width * smoothstep(0.0, 0.05, wires_apart) * smoothstep(0.5, 0.2, wires_apart);
    vec2 pixel = here * short_side() + direction * (part.right ? -fills_the_kink : fills_the_kink) + vec2(-direction.y, direction.x) * edge * reach;
    if (role == SHADOWS) pixel.y += SHADOW_FALLS * half_width;
    vec2 screen = pixel / vec2(max(iResolution.x, iResolution.y), short_side());
    if (is_portrait()) screen = vec2(1.0 - screen.y, screen.x);
    gl_Position = vec4(screen.x * 2.0 - 1.0, 1.0 - screen.y * 2.0, 0.0, 1.0);
}

void draw_straight(int wire, bool sorted) {
    Half part;
    part.upper = part.lower = wire;
    part.right = part.above = true;
    part.falls = part.in_sheet = false;
    part.from = sorted ? NETWORK_END : 0.0;
    part.to = sorted ? 1.0 : NETWORK_START;
    draw_thread(part, number_in(iChannel0, sorted ? layers() : 0, wire), 0.0, LOWER_THREADS);
}

void draw_half(int layer_number, int kind, int pair, int role) {
    Layer layer = layer_at(layer_number);
    if (layer.mirrors) {
        int place = (kind & 1) * threads() / 2 + pair;
        kind = (kind & 2) + (place & 1);
        pair = place >> 1;
    }
    int pairs_in_block = layer.block / 2, in_block = pair % pairs_in_block;
    if (kind == UPPER_RISES || kind == UPPER_FALLS || layer.mirrors) in_block = pairs_in_block - 1 - in_block;
    int first = pair / pairs_in_block * layer.block;
    Half part;
    part.upper = first + in_block;
    part.lower = layer.mirrors ? first + layer.block - 1 - in_block : part.upper + pairs_in_block;
    part.right = kind == LOWER_FALLS || kind == UPPER_RISES;
    part.falls = kind == UPPER_FALLS || kind == LOWER_FALLS;
    part.in_sheet = !layer.mirrors;
    part.above = kind == UPPER_FALLS || kind == UPPER_RISES;
    vec2 span = texelFetch(iChannel0, place_in_table(texel_of(layers() + 1, 0) + layer_number, textureSize(iChannel0, 0).x), 0).xy;
    float middle = 0.5 * (span.x + span.y);
    part.from = part.right ? middle : span.x;
    part.to = part.right ? span.y : middle;

    float number_above = number_in(iChannel0, layer_number, part.upper), number_below = number_in(iChannel0, layer_number, part.lower);
    float difference = number_above - number_below;
    float apart = max(-difference, 0.0) / (NEARNESS_THAT_BENDS * pow(float(layer.block), 0.32));
    float closest = apart * apart / (apart + SLOW_TOUCH * sqrt(wires_to_middle(part)));
    float number = part.right ? (part.above ? min(number_above, number_below) : max(number_above, number_below)) : (part.above ? number_above : number_below);

    bool hidden = role == LOWER_THREADS ? part.falls && closest == 0.0 : closest >= CLOSEST_THAT_LIES_BELOW;
    if (hidden) hide();
    else draw_thread(part, number, closest, role);
}
