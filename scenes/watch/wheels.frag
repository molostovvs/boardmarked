#include "surface.glsl"
#include "regions.glsl"
layout(location = 2) in vec2 from_arm;
layout(location = 3) in vec2 shadow_from_arm;
layout(location = 4) flat in Wheel wheel;

const float LEAF_ADDENDUM = 0.67, LEAF_DEDENDUM = 1.75;

float toothed_edge(float r, float x, float module_size, float addendum, float dedendum, float tooth_width) {
    float half_width = 0.5 * tooth_width * module_size, height = addendum * module_size;
    float y = r - wheel.pitch_radius;
    float flank_radius = (height * height + half_width * half_width) / (2.0 * half_width);
    float tooth = y > 0.0 ? length(vec2(x + flank_radius - half_width, y)) - flank_radius : x - half_width * r / wheel.pitch_radius;
    return rounded_min(tooth, y + dedendum * module_size, 0.25 * module_size);
}

float beside_arm(vec2 p) {
    p.y = abs(p.y);
    vec2 other = vec2(cos(TAU / wheel.arms), sin(TAU / wheel.arms));
    return min(p.x > 0.0 ? p.y : length(p), abs(p.y * other.x - p.x * other.y));
}

float arms_edge(vec2 p) { return spokes(length(p), beside_arm(p), wheel.pitch_radius * HUB, wheel.pitch_radius * RIM, 0.050); }

Look wheel_look() { return Look(param_color * wheel.brightness, BRASS_WASH); }

vec4 teeth() {
    vec2 p = place - wheel.center;
    float r = length(p), d = toothed_edge(r, abs(from_arm.y), wheel.module_size, ADDENDUM, DEDENDUM, TOOTH_WIDTH);
    Layer brass = painted(wheel_look(), d, around(p), circular_grooves(r));
    vec4 result = hides_a_shadow(d) ? vec4(0.0) : shadow(length(shadow_from_arm) - wheel.pitch_radius, wheel.shadow_softness, 0.75);
    put(result, brass);
    put_pitch_circle(result, p, wheel.pitch_radius);
    return result;
}

vec4 arms() {
    vec2 p = place - wheel.center;
    float d = arms_edge(from_arm);
    Layer brass = painted(wheel_look(), d, around(p), circular_grooves(length(p)));
    if (hides_a_shadow(d)) return alone(brass);
    vec4 result = shadow(arms_edge(shadow_from_arm), wheel.shadow_softness, 0.75);
    put(result, brass);
    return result;
}

vec4 pinion() {
    vec2 p = place - wheel.center;
    float r = length(p), angle = atan(from_arm.y, from_arm.x);
    float d = toothed_edge(r, abs(fold(angle, TAU / wheel.arms)) * r, wheel.module_size, LEAF_ADDENDUM, LEAF_DEDENDUM, wheel.leaf_width);
    vec4 result = shadow(length(shadow_from_arm) - wheel.pitch_radius, wheel.shadow_softness, 0.6);
    put(result, painted(STEEL_LOOK, d, around(p), circular_grooves(r)));
    put(result, painted(Look(STEEL * 1.2, STEEL_WASH), r - 0.42 * wheel.pitch_radius, around(p), 1.0));
    return result;
}

const float COILS_INSIDE = 1.0 / 0.052, COILS_OUTSIDE = 1.0 / 0.0235, WHERE_IT_CHANGES = 0.90, CHANGE = 0.03;

vec4 mainspring() {
    vec2 p = place - wheel.center;
    float r = length(p), closer = exp((r - WHERE_IT_CHANGES) / CHANGE);
    Look brass = Look(param_color, BRASS_WASH);
    vec4 result = shadow(length(shadow_from_arm) - wheel.pitch_radius, wheel.shadow_softness, 0.75);
    put(result, painted(brass, BARREL_WALL - r, around(p), circular_grooves(r)));
    if (r > BARREL_WALL) return result;
    float coil = r * COILS_INSIDE + (COILS_OUTSIDE - COILS_INSIDE) * CHANGE * log(1.0 + closer) - atan(p.y, p.x) / TAU;
    float spacing = 1.0 / (COILS_INSIDE + (COILS_OUTSIDE - COILS_INSIDE) * closer / (1.0 + closer));
    float beside = (fract(coil) - 0.5) * spacing;
    vec4 inner = vec4(mix(vec3(0.010), PAPER - 0.02, iLight), 1.0);
    bevel = 0.0025;
    put(inner, painted_with(STEEL_LOOK, abs(beside) - 0.0070, p / r * sign(beside), brushed(place, around(p)) * circular_grooves(r)));
    inner.rgb *= 1.0 - mix(0.75, 0.10, iLight) * smoothstep(0.10, 0.0, BARREL_WALL - r);
    put(result, Layer(inner.rgb, inside(r - BARREL_WALL, pixel)));
    return result;
}

void main() {
    pixel = world_pixel();
    switch (wheel.region) {
        case TEETH_REGION: color = teeth(); break;
        case ARMS_REGION: color = arms(); break;
        case MAINSPRING_REGION: color = mainspring(); break;
        case PINION_REGION: color = pinion(); break;
    }
}
