layout(location = 0) in vec2 from_sun;
layout(location = 2) flat in float sun_radius;
layout(location = 0) out vec4 color;

vec2 from_sun_to_picture() {
    vec2 p = from_sun + sun_on_screen();
    return vec2(p.x * iResolution.y / iResolution.x, p.y) * 0.5 + 0.5;
}

const float END_OF_CORONA = 6.0;

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float corona(float above, float angle) {
    vec2 around = vec2(cos(angle), sin(angle));
    float slow = TAU * phase_of(44);
    float filaments = rough(vec3(around * 3.2 + 0.5 * vec2(cos(slow), sin(slow)), 0.55 * above + 4.0)) - 0.5;
    float wide = noise(vec3(around * 1.5 + 0.4 * vec2(sin(slow), cos(slow)), 9.0));
    return max(0.55 + 0.9 * wide + 1.3 * filaments * smoothstep(0.0, 0.5, above), 0.0);
}

vec3 night(float d, float milky_way) {
    float above = max(d - 0.94 * sun_radius, 0.0) / sun_radius, angle = atan(from_sun.y, from_sun.x);
    float streams = above < END_OF_CORONA ? corona(above, angle) * exp(-above / 0.80) : 0.0;
    vec3 glow = vec3(0.66, 0.47, 0.30) * exp(-above / 0.16) + vec3(0.250, 0.185, 0.128) * streams
        + vec3(0.085, 0.066, 0.050) * exp(-above / 3.6);
    return vec3(0.010, 0.012, 0.017) + vec3(0.150, 0.146, 0.150) * milky_way + param_sun * glow;
}

vec3 paper(float d, float milky_way) {
    float above = (d - sun_radius) / sun_radius, angle = atan(from_sun.y, from_sun.x);
    vec3 c = PAPER - vec3(0.105, 0.098, 0.084) * milky_way - vec3(0.006, 0.030, 0.085) * param_sun * exp(-max(above, 0.0) / 1.6);
    const float RAYS = 144.0;
    float ray = angle / TAU * RAYS;
    int which = int(floor(ray + 0.5));
    float reach = which % 4 == 0 ? 0.95 : which % 2 == 0 ? 0.62 : 0.38;
    float pixels = abs(fract(ray + 0.5) - 0.5) / RAYS * TAU * d / pixel_size();
    float drawn = clamp(0.95 - pixels, 0.0, 1.0) * smoothstep(0.10, 0.13, above) * smoothstep(reach, reach * 0.55, above);
    return mix(c, INK, 0.42 * drawn);
}

void main() {
    float d = length(from_sun);
    vec2 uv = from_sun_to_picture();
    float milky_way = texture(iChannel0, uv).r;
    vec3 c = vec3(0.0);
    if (iLight < 1.0) c += (1.0 - iLight) * night(d, milky_way);
    if (iLight > 0.0) c += iLight * paper(d, milky_way);
    color = vec4(c + grain(gl_FragCoord.xy) * 1.5 / 255.0, 1.0);
}
