#include "field.glsl"
layout(location = 0) out vec2 from_star;
layout(location = 1) out vec3 to_borders;
layout(location = 2) out vec2 place;
layout(location = 3) out vec4 from_corners;
layout(location = 4) flat out vec4 star;
layout(location = 5) flat out vec2 closed;

const float LARGEST_CELL = 0.27;

float distance_to_line(vec2 p, vec2 a, vec2 b) {
    vec2 along = normalize(b - a);
    return along.x * (p.y - a.y) - along.y * (p.x - a.x);
}

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    Star s = star_at(gl_InstanceIndex);
    float reach = LARGEST_CELL * heights_per_field_unit();
    if (s.place.y > 0.0 || s.place.y < -param_horizon - reach || abs(s.place.x) > 0.5 * aspect() + reach) return;
    int count = numbers(gl_InstanceIndex, COUNT_ROW).x, side = gl_VertexIndex / 3, tip = gl_VertexIndex % 3;
    if (side >= count) return;
    vec2 corners[4];
    for (int i = 0; i < 4; i++) {
        int k = (side + i - 1 + count) % count;
        corners[i] = on_screen(s.units + numbers(gl_InstanceIndex, FIRST_CORNER_ROW + k) - 32768);
    }
    place = tip == 0 ? s.place : corners[tip];
    from_star = place - s.place;
    for (int i = 0; i < 3; i++) to_borders[i] = distance_to_line(place, corners[i], corners[i + 1]) * iResolution.y;
    from_corners = vec4(place - corners[1], place - corners[2]) * iResolution.y;
    closed = -vec2(corners[1].y + distance(corners[1], s.place), corners[2].y + distance(corners[2], s.place)) * iResolution.y;
    star = vec4(s.place, random(gl_InstanceIndex), random(gl_InstanceIndex + 7919));
    gl_Position = to_clip(place);
}
