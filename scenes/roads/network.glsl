#include "on-land.glsl"
layout(location = 0) out vec4 ink;
layout(location = 1) out vec2 across;
layout(location = 2) out float traveller;

const int SEGMENTS = 6, CORNERS = 2 * SEGMENTS + 4, ROADS_OF_AN_INSTANCE = 32;
const int TEXELS_OF_A_RECORD = 3, TRAFFIC_CELLS = 360;
const float LONGEST_ROAD = 0.05, OLD_INK_LASTS = 0.08;

struct Look { float width, least_width, margin, overlap_that_hides_the_seam, fewest_travellers; };
struct Stop { vec2 place; float away, travellers; int next; bool busiest_into_next, is_end; };

Stop stop_at(int root, int record) {
    ivec4 texel[TEXELS_OF_A_RECORD];
    for (int i = 0; i < TEXELS_OF_A_RECORD; i++) {
        int at = TEXELS_OF_A_RECORD * record + i;
        texel[i] = numbers(ivec2(at % TABLE_WIDTH, root * ROWS_OF_A_TREE + at / TABLE_WIDTH));
    }
    float away = float(texel[1].z * 256 + texel[1].w) / 65535.0;
    return Stop(place_from(texel[0]), away, float(texel[2].x) / 16.0, texel[1].x * 256 + texel[1].y, texel[2].y > 0, texel[2].z > 0);
}

float traffic_toward_root(float away) {
    float q = away * 90.0 + iTime * float(TRAFFIC_CELLS) / (FLOOD_SECONDS * float(FLOODS));
    int cell = int(floor(q));
    float f = q - float(cell);
    return mix(hash(ivec2(cell % TRAFFIC_CELLS, 3)), hash(ivec2((cell + 1) % TRAFFIC_CELLS, 3)), f * f * (3.0 - 2.0 * f));
}

vec4 ink_of_road(float away, float travellers, float age, bool is_new) {
    float young = is_new ? exp(-max(age, 0.0) / 0.06) : 0.0, settled = is_new ? smoothstep(0.0, 0.19, age) : 1.0;
    float rank = smoothstep(3.5, 11.0, travellers), traffic = traffic_toward_root(away);
    vec3 in_moonlight = mix(param_color, vec3(0.62, 0.70, 0.82), 0.40);
    vec3 night = mix(param_color, in_moonlight, settled) * mix(0.44, 0.60, rank) * mix(0.72, 1.18, traffic);
    night = mix(night, FIRST_LIGHT, 0.75 * young);
    vec3 day = mix(param_color * mix(1.0, 0.82, rank), FRESH_INK, is_new ? freshness_of_ink(age) : 0.0);
    return vec4(mix(night, day, iLight), mix(mix(0.6, 1.0, rank), 1.0, young));
}

void draw_road(bool is_new, int record, Look look) {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    ink = vec4(0.0);
    across = vec2(0.0);
    traveller = 0.0;
    int root = is_new ? root_now() : root_before();
    if (record <= 0 || record >= RECORDS[root]) return;
    Stop a = stop_at(root, record);
    if (a.travellers < look.fewest_travellers) return;
    Stop b = stop_at(root, a.next), c = stop_at(root, b.next);
    if (is_new ? front() < c.away : front() - distance_from_root(iChannel3, b.place, root_now()) > LONGEST_ROAD + OLD_INK_LASTS * iLight) return;

    int corner = clamp(gl_VertexIndex % CORNERS - 1, 0, 2 * SEGMENTS + 1);
    float t = float(corner / 2) / float(SEGMENTS), side = float(corner % 2) * 2.0 - 1.0;
    bool ends_at_root = a.next == 0;
    vec2 from = a.is_end ? a.place : 0.5 * (a.place + b.place), to = ends_at_root ? b.place : 0.5 * (b.place + c.place);
    vec2 bend = ends_at_root ? 0.5 * (from + to) : b.place;
    vec2 place = mix(mix(from, bend, t), mix(bend, to, t), t), along = normalize(mix(bend - from, to - bend, t));
    float away = mix(a.is_end ? a.away : 0.5 * (a.away + b.away), ends_at_root ? b.away : 0.5 * (b.away + c.away), t);
    float travellers = a.busiest_into_next && !ends_at_root ? mix(a.travellers, b.travellers, t) : a.travellers;

    float age = front() - (is_new ? away : distance_from_root(iChannel3, place, root_now()));
    float faded_at_night = smoothstep(-0.050, -0.010, age), faded_by_day = 0.65 * smoothstep(-0.010, 0.0, age) + 0.35 * smoothstep(0.0, OLD_INK_LASTS, age);
    float drawn = is_new ? smoothstep(0.0, 0.012, age) : 1.0 - mix(faded_at_night, faded_by_day, iLight);
    vec3 on_land = just_above_ground(place), seen = projected(on_land);
    vec2 direction = normalize(projected(on_land + vec3(along * 0.01, 0.0)).xy - seen.xy);
    float width = look.width * exp2(0.23 * travellers) * pixels_of_1440() * MIDDLE_DISTANCE / seen.z * (is_new ? mix(0.6, 1.0, smoothstep(0.0, 0.06, age)) : 1.0);
    float half_width = 0.5 * max(width, look.least_width), reach = half_width + look.margin;
    float strength = drawn * smoothstep(look.fewest_travellers, look.fewest_travellers + 2.0, travellers) * min(width / look.least_width, 1.0) * in_front_of_hills(place, seen.xy, 0.10);

    vec2 aside = vec2(-direction.y, direction.x) * side * reach + direction * (t == 1.0 ? look.overlap_that_hides_the_seam : 0.0);
    gl_Position = vec4(clip_from_screen(seen.xy + aside * 2.0 / iResolution.y), 0.0, 1.0);
    across = vec2(side * reach, half_width);
    traveller = away * TRAVELLERS_ON_THE_WAY + iTime * float(TRAVELLERS_IN_A_LOOP) / (FLOOD_SECONDS * float(FLOODS));
    ink = ink_of_road(away, travellers, age, is_new) * vec4(vec3(1.0), strength);
}
