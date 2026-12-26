#include "surface.glsl"

const float STRIPE = 0.105;
const vec2 ALONG_STRIPES = vec2(0.5, 0.8660254);

float bridge_edge(vec2 p) {
    vec2 from_balance = turn(p - BALANCE, -COCK);
    float plate = rounded_max(1.02 - length(from_balance), dot(vec2(0.98, 0.0) - p, vec2(0.94, 0.342)) , 0.08);
    float x = max(from_balance.x, 0.0);
    float cock = length(vec2(from_balance.x - x, from_balance.y)) - 0.150 - 0.05 * x * x;
    return rounded_min(plate, cock, 0.10);
}

float striped(vec2 p) {
    float x = dot(p, vec2(ALONG_STRIPES.y, -ALONG_STRIPES.x)) / STRIPE, f = fract(x);
    vec2 along = turn(ALONG_STRIPES, 1.1 * (f - 0.5));
    return brushed(p, along) * (0.85 + 0.30 * smooth_noise(x * 46.0)) * (0.55 + 0.45 * f);
}

float hatching(vec2 p) {
    const float SPACING = 0.030;
    float x = (p.x - p.y) * 0.70710678 / SPACING;
    return ink_line((abs(fract(x) - 0.5)) * SPACING, 0.9);
}

void put_screw(inout vec4 below, vec2 center, float slot) {
    vec2 p = place - center;
    float r = length(p);
    if (r > 0.10) return;
    put(below, painted(Look(vec3(0.0), PAPER), r - 0.074, around(p), 1.0));
    float cut = abs(dot(p, vec2(-sin(slot), cos(slot)))) - 0.0095;
    put(below, painted(Look(STEEL * 0.9, STEEL_WASH), max(r - 0.062, -cut), around(p), circular_grooves(r)));
}

void put_jewel(inout vec4 below, vec2 center) {
    vec2 p = place - center;
    float r = length(p);
    if (r > 0.12) return;
    put(below, painted(Look(param_color, BRASS_WASH), r - 0.100, around(p), 1.0));
    vec3 deep = param_jewels * (0.22 + 0.9 * smoothstep(0.075, 0.0, length(p - 0.040 * normalize(center - lamp_now.xy))));
    put(below, Layer(mix(deep, mix(PAPER, param_jewels, 0.6), iLight), inside(r - 0.070, pixel)));
    put(below, painted(Look(STEEL, PAPER), r - 0.020, around(p), 1.0));
}

void main() {
    pixel = world_pixel();
    float d = bridge_edge(place);
    color = hides_a_shadow(d) ? vec4(0.0) : shadow(bridge_edge(place - shadow_offset(0.10)), 0.07, 0.75);
    if (d < pixel) {
        Layer plate = painted(STEEL_LOOK, d, ALONG_STRIPES, 0.0);
        float surface = inside(d + BEVEL, pixel);
        plate.color = mix(plate.color, param_color, 0.42 * iLight * surface * hatching(place));
        plate.color += (1.0 - iLight) * surface * STEEL * 0.42 * striped(place) * param_contrast;
        put(color, plate);
        put_screw(color, vec2(2.12, 0.66), 0.7);
        put_screw(color, vec2(1.22, 0.86), 2.1);
        put_jewel(color, BALANCE);
    }
}
