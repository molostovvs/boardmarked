#include "on-land.glsl"
layout(location = 0) out vec4 ink;
layout(location = 1) out vec2 around;

const vec2 QUAD[6] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

vec2 center_of_town(int town) { return place_from(numbers(ivec2(town, ROW_OF_TOWNS))); }
float size_of_town(int town) { return texelFetch(iChannel0, ivec2(TOWNS + town, ROW_OF_TOWNS), 0).r; }

float age_of_town(vec2 center) { return front() - distance_from_root(iChannel3, center, root_now()); }

float just_reached(vec2 center) {
    float age = age_of_town(center);
    return smoothstep(0.0, 0.02, age) * exp(-max(age, 0.0) / 0.06);
}

void place_light(vec2 place, float radius_at_1440, vec4 light) {
    vec3 seen = projected(just_above_ground(place));
    const float LEAST_RADIUS = 1.5;
    float wanted = radius_at_1440 * pixels_of_1440() * MIDDLE_DISTANCE / seen.z, radius = max(wanted, LEAST_RADIUS), thinner = min(wanted / LEAST_RADIUS, 1.0);
    around = QUAD[gl_VertexIndex % 6];
    gl_Position = vec4(clip_from_screen(seen.xy + around * radius * 2.0 / iResolution.y), 0.0, 1.0);
    ink = in_front_of_hills(place, seen.xy, 0.06) * thinner * light;
}
