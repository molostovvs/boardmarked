const float TAU = 6.2831853, LOOP_SECONDS = 1200.0, GRAVITY = 9.81, PACE = 0.5;
const float EYE_HEIGHT = 5.5, FOCAL_LENGTH = 2.0, HORIZON = 0.30;
const float MOON_ALTITUDE = 0.42;
const float LONG_TILE = 19.0, SHORT_TILE = 4.1;
const vec2 WIND = vec2(0.42, -0.91);


float aspect() { return iResolution.x / iResolution.y; }

float turning(float wave_number) {
    float turns = round(PACE * sqrt(GRAVITY * wave_number) * LOOP_SECONDS / TAU);
    return fract(turns * iTime / LOOP_SECONDS) * TAU;
}

float seen_as_wave_at_this_speed(float wave_number) {
    float turned = PACE * sqrt(GRAVITY * wave_number) * iTimeDelta;
    return exp(-0.11 * turned * turned);
}

vec3 moon_direction() {
    vec2 across = normalize(vec2(param_moon * aspect() / FOCAL_LENGTH, 1.0));
    return vec3(across * cos(MOON_ALTITUDE), sin(MOON_ALTITUDE));
}

vec3 moonlight() { return param_color * param_color; }

vec3 sky_light(vec3 direction, vec3 moon) {
    float up = max(direction.z, 0.0), toward_moon = max(dot(direction, moon), 0.0);
    float glow = toward_moon * toward_moon;
    glow *= glow; glow *= glow;
    float haze = exp(-mix(6.0, 4.5, iLight) * up);
    vec3 night = mix(vec3(0.0042, 0.0074, 0.0128), vec3(0.0230, 0.0365, 0.0530), haze);
    night += moonlight() * vec3(0.72, 0.95, 1.20) * glow * (0.013 + 0.020 * haze);
    vec3 morning = mix(vec3(0.62, 0.69, 0.74), vec3(0.83, 0.86, 0.87), haze) + moonlight() * 0.13 * glow;
    return mix(night, morning, iLight);
}

vec3 with_clouds(vec3 sky, vec3 direction, vec3 moon, float cloud) {
    float near_moon = pow(max(dot(direction, moon), 0.0), 10.0);
    vec3 at_night = sky * 0.55 + moonlight() * vec3(0.80, 0.95, 1.12) * 0.085 * near_moon;
    vec3 in_the_morning = vec3(0.10, 0.10, 0.095);
    return sky + cloud * smoothstep(0.03, 0.20, direction.z) * mix(at_night, in_the_morning, iLight);
}

vec3 to_screen(vec3 light) { return sqrt(light / (1.0 + light * mix(0.40, 0.08, iLight))); }

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
