#include "table.glsl"

ivec4 numbers(ivec2 texel) { return ivec4(round(texelFetch(iChannel0, texel, 0) * 255.0)); }
vec2 place_from(ivec4 bytes) { return (vec2(bytes.x * 256 + bytes.y, bytes.z * 256 + bytes.w) / 65535.0 - vec2(0.5, 0.0)) * LAND; }

vec3 just_above_ground(vec2 place) {
    const float LIFT = 0.002;
    return vec3(place, height_in(textureLod(iChannel1, map_of(place), 0.0)) + LIFT);
}

float in_front_of_hills(vec2 place, vec2 seen, float tolerance) {
    float height = textureLod(iChannel2, clip_from_screen(seen) * 0.5 + 0.5, 0.0).a * HIGHEST;
    return 1.0 - smoothstep(0.3 * tolerance, tolerance, place.y - ground_at(seen, height).y);
}
