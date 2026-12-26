#include "network.glsl"
layout(location = 3) out vec2 pixels_from_middle;
layout(location = 4) out float radius;

const int INSTANCES_OF_A_TREE = 37, MOST_ON_A_ROAD = 3, TRAVELLERS_IN_A_LOOP_BY_DAY = 520;
const float NOBODY = -1.0;
const vec2 AROUND_A_CIRCLE[3] = vec2[](vec2(0.0, 2.0), vec2(-1.7321, -1.0), vec2(1.7321, -1.0));

float pixels_between(vec2 a, vec2 b) {
    return 0.5 * iResolution.y * length(projected(just_above_ground(a)).xy - projected(just_above_ground(b)).xy);
}

float room_on(Stop a, Stop b) {
    float travellers_between = max((a.away - b.away) * TRAVELLERS_ON_THE_WAY, 1e-4);
    return smoothstep(12.0, 30.0, pixels_between(a.place, b.place) / pixels_of_1440() / travellers_between) * smoothstep(4.0, 2.5, travellers_between);
}

float place_of_traveller(float first, float last, int place_in_queue) {
    int ahead = 0;
    for (int number = int(floor(first)); float(number) < last; number++) {
        float seed = seed_of_traveller(number % TRAVELLERS_IN_A_LOOP_BY_DAY), at = float(number) + seat_of_traveller(seed);
        if (seed > SHARE_ON_THE_ROAD || at < first || at >= last) continue;
        if (ahead == place_in_queue) return at;
        ahead++;
    }
    return NOBODY;
}

void main() {
    const float FEWEST_TRAVELLERS = 8.5, RADIUS = 6.4, LEAST_RADIUS = 3.0;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (iLight == 0.0) return;
    bool is_new = gl_InstanceIndex >= INSTANCES_OF_A_TREE;
    int root = is_new ? root_now() : root_before(), corner = gl_VertexIndex % 3, place_in_queue = gl_VertexIndex / 3 % MOST_ON_A_ROAD;
    Stop a = stop_at(root, (gl_InstanceIndex % INSTANCES_OF_A_TREE) * ROADS_OF_AN_INSTANCE + gl_VertexIndex / (3 * MOST_ON_A_ROAD));
    if (a.travellers < FEWEST_TRAVELLERS || a.next == 0) return;
    Stop b = stop_at(root, a.next), c = stop_at(root, b.next);

    float gone = iTime * float(TRAVELLERS_IN_A_LOOP_BY_DAY) / (FLOOD_SECONDS * float(FLOODS));
    float first = 0.5 * (b.away + c.away) * TRAVELLERS_ON_THE_WAY + gone, last = 0.5 * (a.away + b.away) * TRAVELLERS_ON_THE_WAY + gone;
    float at = place_of_traveller(first, last, place_in_queue);
    if (at == NOBODY) return;

    float t = (last - at) / (last - first), away = (at - gone) / TRAVELLERS_ON_THE_WAY, travellers = mix(0.5 * (a.travellers + b.travellers), 0.5 * (b.travellers + c.travellers), t);
    vec2 place = mix(mix(0.5 * (a.place + b.place), b.place, t), mix(b.place, 0.5 * (b.place + c.place), t), t);
    vec3 seen = projected(just_above_ground(place));
    float age = front() - (is_new ? away : distance_from_root(iChannel3, place, root_now()));
    float on_the_way = (is_new ? smoothstep(0.01, 0.03, age) : smoothstep(0.0, -0.02, age)) * smoothstep(FEWEST_TRAVELLERS, FEWEST_TRAVELLERS + 1.0, travellers);
    float slow_enough = 1.0 - smoothstep(0.1, 0.3, iTimeDelta), size = mix(0.75, 1.0, smoothstep(9.0, 12.5, travellers)) * MIDDLE_DISTANCE / seen.z;
    radius = max(RADIUS * size * pixels_of_1440(), LEAST_RADIUS) * mix(room_on(a, b), room_on(b, c), t) * on_the_way * slow_enough * in_front_of_hills(place, seen.xy, 0.10);
    pixels_from_middle = AROUND_A_CIRCLE[corner] * (radius + 1.0);
    ink = ink_of_road(away, travellers, age, is_new);
    if (radius > 0.0) gl_Position = vec4(clip_from_screen(seen.xy + pixels_from_middle * 2.0 / iResolution.y), 0.0, 1.0);
}
