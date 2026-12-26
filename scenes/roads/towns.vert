#include "towns.glsl"
const int LAMPS = 10;
const float GOLDEN_ANGLE = 2.39996, ON_LAND = 0.505;

vec2 place_of_lamp(int town, int lamp, float size) {
    vec2 center = center_of_town(town);
    if (lamp == 0) return center;
    float angle = GOLDEN_ANGLE * float(lamp) + TAU * hash(ivec2(town, 5));
    float away = (0.35 + 0.65 * hash(ivec2(town, lamp + 9))) * sqrt(float(lamp) / float(LAMPS)) * (0.014 + 0.022 * size);
    return center + away * vec2(cos(angle), sin(angle));
}

void main() {
    int town = gl_InstanceIndex, lamp = gl_VertexIndex / 6;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    ink = vec4(0.0);
    around = vec2(0.0);
    float size = size_of_town(town);
    vec2 place = place_of_lamp(town, lamp, size);
    if (float(lamp) > 1.0 + size * float(LAMPS) || textureLod(iChannel1, map_of(place), 0.0).b < ON_LAND) return;
    float reached = just_reached(center_of_town(town)), strength = (0.5 + 0.5 * hash(ivec2(town, lamp + 40))) * (lamp == 0 ? 1.3 : 0.95);
    vec3 night = mix(param_color, FIRST_LIGHT, 0.5 * reached) * strength * (0.80 + 0.6 * reached);
    float age = age_of_town(center_of_town(town));
    vec4 day = vec4(mix(param_color * 0.8, FRESH_INK, smoothstep(0.0, 0.012, age) * freshness_of_ink(age)), 1.0) * min(0.85 * strength, 1.0);
    place_light(place, lamp == 0 ? 4.8 : 3.6, mix(vec4(night, 0.0), day, iLight));
}
