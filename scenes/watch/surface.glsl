layout(location = 0) in vec2 place;
layout(location = 1) flat in vec3 lamp_now;
layout(location = 0) out vec4 color;

const vec3 STEEL = vec3(0.66, 0.71, 0.78);
const vec3 STEEL_WASH = vec3(0.855, 0.875, 0.890), BRASS_WASH = vec3(0.950, 0.918, 0.838);
const float BEVEL = 0.0065, OPACITY_OF_WASH = 0.88;
const float SURFACE_IN_THE_DARK = 0.045, SURFACE_IN_THE_LIGHT = 0.50;

struct Look { vec3 metal; vec3 wash; };
struct Layer { vec3 color; float cover; };

float pixel, bevel = BEVEL;

float fold(float angle, float period) { return (fract(angle / period + 0.5) - 0.5) * period; }

float rounded_max(float a, float b, float radius) {
    vec2 u = max(vec2(radius + a, radius + b), 0.0);
    return min(-radius, max(a, b)) + length(u);
}

float rounded_min(float a, float b, float radius) { return -rounded_max(-a, -b, radius); }

float spokes(float r, float beside, float hub, float rim, float half_width) {
    float arm = beside - half_width * (1.25 - 0.45 * (r - hub) / (rim - hub));
    return -rounded_max(rounded_max(r - rim, hub - r, 0.0), -arm, 0.045);
}

vec2 slope(float d) {
    vec2 g = vec2(dFdx(d) * sign(dFdx(place.x)), dFdy(d) * sign(dFdy(place.y)));
    return g / max(length(g), 1e-6);
}

float brushed(vec2 p, vec2 along) { return glint_of_lamp(lamp_now, p, along) + glint_of_window(p, along); }

vec3 lit_metal(vec3 metal, float d, vec2 outward, float reflection) {
    float edge = inside(-d - bevel, 1.5 * pixel);
    float surface = SURFACE_IN_THE_DARK + SURFACE_IN_THE_LIGHT * reflection;
    if (edge == 0.0) return metal * surface * param_contrast;
    float facing = dot(outward, normalize(lamp_now.xy - place));
    float chamfer = 0.10 + 0.80 * pow(max(facing, 0.0), 2.0) + 0.08 * max(-facing, 0.0);
    return metal * mix(surface, chamfer, edge) * param_contrast;
}

vec3 inked(vec3 wash, float d, vec2 outward) {
    float shaded_side = max(dot(outward, normalize(vec2(1.0, -1.0))), 0.0);
    float width = 1.3 + 1.5 * shaded_side;
    float pooled_wash = 0.055 * exp(-max(-d, 0.0) / 0.012) + 0.05 * shaded_side * exp(-max(-d, 0.0) / 0.030);
    float ink = max(ink_line(d + 0.5 * width * pixel, width), 0.30 * ink_line(d + bevel + 2.0 * pixel, 0.9));
    return mix(wash - pooled_wash, param_color, min(ink * param_contrast, 1.0));
}

bool is_outside(float d) { return d >= 0.65 * pixel; }

Layer painted_with(Look look, float d, vec2 outward, float reflection) {
    if (is_outside(d)) return Layer(vec3(0.0), 0.0);
    vec3 result = vec3(0.0);
    if (iLight < 1.0) result += (1.0 - iLight) * lit_metal(look.metal, d, outward, reflection);
    if (iLight > 0.0) result += iLight * inked(look.wash, d, outward);
    return Layer(result, inside(d, 1.3 * pixel) * mix(1.0, OPACITY_OF_WASH, iLight));
}

const Look STEEL_LOOK = Look(STEEL, STEEL_WASH);

Layer painted(Look look, float d, vec2 along, float grooves) {
    vec2 outward = slope(d);
    if (is_outside(d)) return Layer(vec3(0.0), 0.0);
    return painted_with(look, d, outward, brushed(place, along) * grooves);
}

bool hides_a_shadow(float d) { return d < -0.65 * pixel; }

vec4 alone(Layer layer) { return vec4(layer.color, 1.0) * layer.cover; }

void put(inout vec4 below, Layer layer) { below = vec4(layer.color, 1.0) * layer.cover + below * (1.0 - layer.cover); }

vec4 shadow(float d, float softness, float strength) {
    float s = smoothstep(softness, -softness, d) * strength;
    return vec4(param_color * s * 0.05 * iLight, s * mix(1.0, 0.05, iLight));
}

float circular_grooves(float r) { return 0.70 + 0.60 * smooth_noise(r * 460.0); }

vec2 shadow_offset(float height) { return height * (place - lamp_now.xy) * 0.6; }

void put_pitch_circle(inout vec4 below, vec2 from_center, float radius) {
    float line = ink_line(length(from_center) - radius, 0.9);
    if (iLight * line == 0.0) return;
    float dashes = round(TAU * radius / DASH_DOT_PERIOD);
    float along = atan(from_center.y, from_center.x) / TAU * dashes * DASH_DOT_PERIOD;
    put(below, Layer(param_color, 0.55 * iLight * line * dash_dot(along)));
}
