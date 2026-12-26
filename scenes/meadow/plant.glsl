layout(location = 0) out vec4 light;
layout(location = 1) out vec4 shape;
layout(location = 2) out float along_head;
layout(location = 3) flat out ivec2 kind;

const int LEAF = 0, OAT = 1, TIMOTHY = 2, FESCUE = 3, UMBEL = 4;
const float SPARE_PIXELS = 0.5, MOST_STALKS = 0.30, STIFFNESS_OF_THE_FOOT = 1.7;

struct Species { float height; float half_width; float head_length; float head_half_width; float rest_bend; float wind_bend; };
const Species SPECIES[5] = Species[](
    Species(0.80, 0.0050, 0.00, 0.000, 1.55, 1.55),
    Species(1.00, 0.0010, 0.23, 0.042, 1.30, 1.05),
    Species(0.90, 0.0012, 0.075, 0.0062, 0.16, 0.62),
    Species(0.94, 0.0009, 0.20, 0.018, 0.85, 1.05),
    Species(0.96, 0.0019, 0.050, 0.068, 0.14, 0.40));

struct Layer { float farthest; float nearest; int plants; int rows; int head_rows; uint seed; float tallness; float blur_pixels; };

int species_at(vec2 ground, vec2 chance) {
    if (chance.x > MOST_STALKS) return LEAF;
    float stalks = 0.04 + 0.26 * smooth_noise(ground * 0.8 + 40.0);
    if (chance.x > stalks) return LEAF;
    float umbels = 0.10 * smoothstep(0.52, 0.80, smooth_noise(ground * 0.42 + 70.0));
    if (chance.y < umbels) return UMBEL;
    float patches = smooth_noise(ground * 0.55 + 90.0) + 0.5 * (fract(chance.y * 91.0) - 0.5);
    return patches < 0.45 ? OAT : patches < 0.58 ? TIMOTHY : FESCUE;
}

float width_of_head(int species, float along) {
    float widest = species == OAT ? 1.13 : species == FESCUE ? 1.29 : 2.0;
    return min(widest - 0.64 * along, 1.0);
}

float light_of_fireflies(vec3 here) {
    const float REACH = 3.2, FARTHEST_HOME = 4.0, FARTHEST_LIT = 12.5, SIZE = 0.020;
    if (iLight == 1.0 || here.z > FARTHEST_LIT) return 0.0;
    float sum = 0.0;
    for (int i = 0; i < MOST_FIREFLIES; i++) {
        if (i >= param_fireflies) break;
        vec4 chance = FIREFLY_CHANCE[i];
        vec3 from_home = here - firefly_home(i, chance);
        if (dot(from_home, from_home) > FARTHEST_HOME * FARTHEST_HOME) continue;
        vec3 away = from_home - firefly_wander(i);
        sum += firefly_pulse(chance) * max(1.0 / (SIZE + dot(away, away)) - 1.0 / (SIZE + REACH * REACH), 0.0);
    }
    return 0.026 * sum;
}

void draw_plant(Layer layer, int plant, int corner) {
    vec4 chance = random(uvec2(plant, layer.seed)), more = random(uvec2(plant, layer.seed + 1u));
    float z = layer.farthest * pow(layer.nearest / layer.farthest, (float(plant) + chance.w) / float(layer.plants));
    float x = (chance.x * 2.0 - 1.0) * (aspect() * z / FOCAL_LENGTH + 0.4);
    vec2 ground = vec2(x, z);
    int species = species_at(ground, vec2(chance.y, fract(more.x * 53.0)));
    Species s = SPECIES[species];

    float growth = 0.72 + 0.5 * smooth_noise(ground * 0.7), size = growth * (0.72 + 0.5 * more.x) * layer.tallness;
    float height = s.height * size;
    int row = corner >> 1, head_rows = species == LEAF ? 0 : layer.head_rows;
    float head_start = 1.0 - s.head_length / s.height;
    float hidden = 0.12;
    float up = row < layer.rows - head_rows
        ? mix(hidden, head_start, float(row) / float(layer.rows - head_rows - (species == LEAF ? 1 : 0)))
        : mix(head_start, 1.0, float(row - layer.rows + head_rows) / float(layer.head_rows - 1));
    if (species == LEAF) up = mix(hidden, 1.0, float(row) / float(layer.rows - 1));

    float wind = wind_at(ground, iTime - 0.40 * up);
    float turn = TAU * more.y;
    vec2 swing = vec2(floor(LOOP_SECONDS * mix(0.30, 0.55, more.z)), floor(LOOP_SECONDS * mix(0.17, 0.29, more.w)));
    vec2 sway = sin(swing * loop_angle() + TAU * chance.zw - 1.1 * up) * (0.05 + 0.13 * wind) * moving_slower_than_frames(0.55);
    float rest = s.rest_bend * (0.35 + 1.0 * chance.z);
    vec2 bend = rest * (vec2(cos(turn), sin(turn)) + 0.45 * WIND_WAY) + s.wind_bend * wind * WIND_WAY + sway * (species == LEAF ? 1.0 : 0.55);
    float curve = max(length(bend), 0.001), angle = curve * pow(up, STIFFNESS_OF_THE_FOOT), chord = angle / (1.0 + STIFFNESS_OF_THE_FOOT);
    vec2 way = bend / curve;
    float out_from_root = sin(chord) * up * height, above = cos(chord) * up * height;
    vec3 place = vec3(x + way.x * out_from_root, above - EYE_HEIGHT, z + way.y * out_from_root);
    float to_screen = FOCAL_LENGTH / max(place.z, 0.3), pixels = 0.5 * iResolution.y * to_screen;
    vec2 p = vec2(place.x, place.y) * to_screen + vec2(0.0, HORIZON);

    vec2 along = vec2(way.x * sin(angle), cos(angle) - way.y * sin(angle) * p.y / FOCAL_LENGTH);
    along /= max(length(along), 0.001);
    float side = float(corner & 1) * 2.0 - 1.0;

    float leaf_width = s.half_width * size;
    if (species == LEAF) {
        float twist = 0.62 + 0.38 * abs(cos(2.4 * up + TAU * more.w));
        leaf_width *= (0.45 + 1.1 * more.z * more.z) * twist * (1.0 - pow(up, 2.6)) * smoothstep(-0.25, 0.35, up);
    }
    bool in_head = row >= layer.rows - head_rows && species != LEAF;
    float wanted = leaf_width * pixels, thinnest = 0.55;
    float half_width = max(wanted, thinnest);
    float opacity = min(wanted / half_width, 1.0);
    along_head = in_head ? float(row - layer.rows + head_rows) / float(layer.head_rows - 1) : -1.0;
    float half_strip = (in_head ? s.head_half_width * size * pixels * width_of_head(species, along_head) : half_width) + SPARE_PIXELS + layer.blur_pixels;
    p += vec2(-along.y, along.x) * side * half_strip * 2.0 / iResolution.y;

    float foreground = smoothstep(1.5, 3.1, z), moon = moonlight(p.x), pale = paleness(wind);
    float patches = smooth_noise(ground * 0.35 + 20.0);
    float dryness = clamp(0.15 + 0.7 * patches + 0.5 * (more.x - 0.5) + (species == LEAF ? 0.0 : 0.35), 0.0, 1.0);
    float lit = pow(up, 1.5) * (0.18 + 0.36 * more.w * more.w + 1.35 * pale * mix(0.12, 1.0, foreground)) * (0.8 + 0.4 * patches);
    float night_tone = (0.055 + 0.64 * lit * moon) * mix(0.14, 1.0, foreground);
    float day_tone = clamp((0.10 + 0.62 * lit) * mix(0.35, 1.0, foreground) + 0.10 * foreground, 0.0, 1.0);
    vec3 color = grass_color(mix(night_tone, day_tone, iLight), dryness, vec3(1.0));
    if (species == UMBEL && in_head) color = mix(color * 1.7, mix(PAPER, vec3(1.0), 0.5) * mix(0.9, 1.0, foreground), iLight);

    color += param_glow * light_of_fireflies(vec3(place.x, above, place.z)) * (0.25 + 0.75 * up) * mix(0.25, 1.0, foreground);

    float fade_in = smoothstep(layer.farthest, layer.farthest * 0.72, z);
    light = vec4(mix(color, mist(), haze(z)), opacity * smoothstep(hidden, hidden + 0.25, up) * mix(1.0, fade_in, step(20.0, layer.farthest)));
    float sharpness = 1.0 / (1.0 + 2.0 * layer.blur_pixels), across = side * half_strip;
    float share_of_the_lit_half = 0.5 + across / (0.24 * max(half_width, 1.0));
    shape = vec4(across, half_width, sharpness, species == LEAF ? share_of_the_lit_half : s.head_half_width * size * pixels);
    if (row == layer.rows - head_rows - 1 && species != LEAF) along_head = 0.0;
    kind = ivec2(species, int(chance.x * 65535.0));
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}

void draw_plant_of_many(Layer layer, int first, int plants_of_an_instance) {
    int corners = 2 * layer.rows, corners_with_joints = corners + 2;
    draw_plant(layer, first + gl_InstanceIndex * plants_of_an_instance + gl_VertexIndex / corners_with_joints, clamp(gl_VertexIndex % corners_with_joints - 1, 0, corners - 1));
}
