const float TAU = 6.2831853, LOOP_SECONDS = 720.0;
const float FIRST_SEEN = -0.4, LAST_SEEN = 7.2, AIR_HIDES_ALL = 9.0;
const float ANGLE_OF_BEND = 1.4, PLACE_OF_BEND = 0.6, SOFTNESS_OF_BEND = 0.95;
const vec3 EYE = vec3(0.3, 0.82, -0.3);
const float LOOKS_DOWN = 0.62, LOOKS_TO_THE_RIGHT = 0.5, FOCAL_LENGTH = 1.1, FOCAL_LENGTH_IN_PORTRAIT = 0.75, FOCAL_LENGTH_OF_TWO_SCREENS = 1.35;

float whole_turns(float count) { return fract(count * iTime / LOOP_SECONDS) * TAU; }

struct Point { vec2 pixel; vec3 world; float pixels_in_width; };

float focal_length() {
    float shape = iResolution.x / iResolution.y;
    return shape < 1.0 ? FOCAL_LENGTH_IN_PORTRAIT : mix(FOCAL_LENGTH, FOCAL_LENGTH_OF_TWO_SCREENS, smoothstep(2.4, 3.56, shape));
}

Point seen(vec3 world) {
    vec3 d = world - EYE;
    vec2 side = vec2(cos(LOOKS_TO_THE_RIGHT), sin(LOOKS_TO_THE_RIGHT)), down = vec2(cos(LOOKS_DOWN), sin(LOOKS_DOWN));
    d = vec3(side.x * d.x - side.y * d.z, d.y, side.y * d.x + side.x * d.z);
    d = vec3(d.x, down.x * d.y + down.y * d.z, down.x * d.z - down.y * d.y);
    float zoom = focal_length() * iResolution.y / max(d.z, 0.05);
    return Point(0.5 * iResolution.xy + zoom * vec2(d.x, -d.y), world, zoom);
}

vec2 on_ground(float along, float across) {
    vec2 before_bend = vec2(0.0, 1.0), change = vec2(sin(ANGLE_OF_BEND), cos(ANGLE_OF_BEND)) - before_bend;
    float from_bend = along - PLACE_OF_BEND, softened = sqrt(from_bend * from_bend + SOFTNESS_OF_BEND * SOFTNESS_OF_BEND);
    vec2 middle = along * before_bend + 0.5 * (from_bend + softened) * change;
    vec2 ahead = normalize(before_bend + 0.5 * (1.0 + from_bend / softened) * change), to_the_right = vec2(ahead.y, -ahead.x);
    float sway = 0.10 * sin(1.7 * along + whole_turns(7.0)) * smoothstep(0.0, 1.0, along);
    return middle + (across + sway) * to_the_right;
}

vec3 on_cloth(float along, float across, float above) {
    float swell = 0.055 * sin(3.1 * along + 1.4 * across + whole_turns(41.0)) + 0.025 * sin(5.7 * along - 2.6 * across - whole_turns(29.0));
    swell *= mix(1.0, 0.5, smoothstep(1.0, 4.0, along));
    float bank = 0.22 * sin(1.3 * along + whole_turns(11.0));
    vec2 place = on_ground(along, across);
    return vec3(place.x, swell + bank * across + above, place.y);
}

Point seen_on_cloth(float along, float across, float above) { return seen(on_cloth(along, across, above)); }

vec4 on_screen(vec2 pixel) { return vec4(pixel.x / iResolution.x * 2.0 - 1.0, 1.0 - pixel.y / iResolution.y * 2.0, 0.0, 1.0); }

vec3 air_color() { return mix(vec3(0.020, 0.023, 0.031), vec3(0.957, 0.947, 0.927), iLight); }

float clear_air(float along) { return smoothstep(AIR_HIDES_ALL, 0.4 * AIR_HIDES_ALL, along); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
