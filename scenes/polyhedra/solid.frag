#include "faces.glsl"

layout(location = 0) out vec4 color;

const float HALF_LINE_PIXELS = 0.85, GLOW_PIXELS = 26.0;
const vec3 SECOND_LAMP = vec3(4.2, -0.8, 2.4);

float pixels(float distance_on_screen) { return distance_on_screen * 0.5 * iResolution.y; }

float line(float d) {
    float half_line = max(HALF_LINE_PIXELS * iResolution.y / 1440.0, 0.7);
    return 1.0 - smoothstep(half_line - 0.7, half_line + 0.7, d);
}

float glow(float d) { return exp(-3.0 * d / (GLOW_PIXELS * iResolution.y / 1440.0)); }

float glint(Face a, Face b, vec3 at, vec3 lamp) {
    vec3 outward = normalize(a.normal + b.normal + vec3(0.0, 0.0, 1e-4)), halfway = normalize(normalize(lamp - at) + vec3(0.0, 0.0, 1.0));
    return pow(max(dot(outward, halfway), 0.0), 10.0);
}

float soft_window(vec3 at, vec3 direction, vec3 lamp, vec2 size) {
    vec3 towards = normalize(lamp), side = normalize(cross(vec3(0.0, 1.0, 0.0), towards)), up = cross(towards, side);
    vec3 ray = direction + 0.22 * at;
    float ahead = dot(ray, towards);
    vec2 hit = abs(vec2(dot(ray, side), dot(ray, up)) / max(ahead, 0.05)) / size;
    vec2 inside = 1.0 - smoothstep(0.2, 1.5, hit);
    return ahead > 0.05 ? inside.x * inside.y : 0.0;
}

vec2 light_in_glass(vec3 at, vec3 normal) {
    vec3 view = normalize(vec3(place, -ZOOM)), mirrored = reflect(view, normal);
    float grazing = 1.0 - abs(dot(view, normal));
    float mirror = 0.45 + 0.55 * grazing * grazing;
    return mirror * vec2(0.13 + 0.09 * mirrored.y + soft_window(at, mirrored, LAMP, vec2(1.05, 0.65)),
        soft_window(at, mirrored, SECOND_LAMP, vec2(0.45, 1.1)));
}

vec3 point_at(float nearness) { return vec3(0.0, 0.0, CAMERA_DISTANCE) + vec3(place, -ZOOM) / max(nearness, 0.1); }

vec4 wash(vec3 pigment, float density) { return vec4(pigment, 1.0) * clamp(density, 0.0, 1.0); }

vec4 over(vec4 top, vec4 below) { return top + below * (1.0 - top.a); }

void main() {
    if (dot(place, place) > REACH * REACH) discard;
    Face front, back;
    find_faces(front, back);
    vec3 front_point = point_at(front.nearness), back_point = point_at(back.nearness);
    float beyond = -1e9;
    vec2 lines = vec2(0.0), glows = vec2(0.0);
    for (int i = 0; i < FACES; i++) {
        Face f = face_at(i), seen = f.front ? front : back;
        beyond = max(beyond, beyond_outline(f, front, back));
        float d = pixels(distance_to_edge(f, seen)), light = crease(f, seen) * (0.54 + 0.46 * glint(f, seen, front_point, LAMP));
        vec2 layer = f.front ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
        lines = max(lines, layer * line(d) * light);
        glows = max(glows, layer * glow(d) * light);
    }
    bool inside = front.nearness > back.nearness;
    float outline = 0.60 + 0.40 * glint(front, back, front_point, LAMP);
    lines = max(lines * float(inside), vec2(line(pixels(abs(beyond))) * outline, 0.0));
    glows = max(glows * float(inside), vec2(glow(pixels(abs(beyond))) * outline, 0.0));
    vec2 glass = vec2(0.0);
    vec4 washes = vec4(0.0);
    if (inside) {
        glass = param_glass * (light_in_glass(front_point, front.normal) + 0.4 * light_in_glass(back_point, -back.normal));
        float shade = 0.5 - 0.5 * dot(front.normal, normalize(LAMP)), shade_behind = 0.5 + 0.5 * dot(back.normal, normalize(LAMP));
        float pooled = 1.0 + param_glow * glows.x;
        washes = over(wash(param_color, param_glass * pooled * (0.05 + 0.52 * shade * shade + 0.08 * shade_behind)),
            wash(param_gleam, 0.85 * pooled * glass.y));
    }
    float edges = max(lines.x, 0.25 * lines.y);
    vec3 night = param_color * (edges + 0.30 * param_glow * (glows.x + 0.36 * glows.y) + 0.62 * glass.x) + param_gleam * 0.55 * glass.y;
    vec4 day = over(wash(param_color, 1.35 * edges), washes);
    vec2 dither = vec2(1.5 * grain(gl_FragCoord.xy), grain(gl_FragCoord.yx + 71.0) * iLight) / 255.0;
    color = mix(vec4(night, 0.0), day, iLight) + dither.xxxy;
}
