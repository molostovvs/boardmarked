layout(location = 0) in vec2 place;
layout(location = 1) flat in int body;
layout(location = 2) flat in float radius_in_pixels;
layout(location = 3) flat in vec3 to_sun;
layout(location = 4) flat in mat3 surface_from_frame;
layout(location = 0) out vec4 color;

vec3 rocky(vec3 s, vec3 dark, vec3 bright, float scale) {
    float craters = noise(s * scale * 4.0);
    return mix(dark, bright, smoothstep(0.30, 0.70, rough(s * scale))) * (0.88 + 0.24 * craters);
}

vec3 earth(vec3 s) {
    float land = smoothstep(0.52, 0.55, rough(s * 1.9 + 11.0)), dry = noise(s * 3.0 + 20.0);
    vec3 ground = mix(vec3(0.24, 0.29, 0.20), vec3(0.50, 0.43, 0.32), smoothstep(0.35, 0.65, dry));
    vec3 c = mix(vec3(0.15, 0.23, 0.33), ground, land);
    c = mix(c, vec3(0.84, 0.86, 0.88), smoothstep(0.90, 0.95, abs(s.z) + 0.16 * (rough(s * 6.0) - 0.5)));
    float clouds = smoothstep(0.48, 0.70, rough(vec3(s.xy * 2.2, s.z * 4.2) + 31.0));
    return mix(c, vec3(0.88, 0.89, 0.90), 0.85 * clouds);
}

vec3 mars(vec3 s) {
    vec3 c = rocky(s + 4.0, vec3(0.36, 0.25, 0.19), vec3(0.66, 0.45, 0.31), 2.1);
    return mix(c, vec3(0.82, 0.79, 0.76), smoothstep(0.90, 0.94, s.z + 0.03 * noise(s * 9.0)));
}

vec3 jupiter(vec3 s) {
    float around = atan(s.y, s.x), calm_at_poles = 1.0 - s.z * s.z;
    vec2 from_spot = vec2(1.0 - cos(around - 1.0), (s.z + 0.37) * 2.4);
    float spot = length(vec2(sin(around - 1.0) * step(from_spot.x, 1.0) + step(1.0, from_spot.x), from_spot.y));
    vec3 stretched = vec3(s.xy * 3.0, s.z * 15.0);
    float coarse = rough(stretched + 3.0) - 0.5;
    float swirl = rough(stretched * vec3(2.4, 2.4, 1.7) + vec3(5.0 * coarse, 3.0 * coarse, 2.4 * coarse) + 12.0) - 0.5;
    float latitude = s.z + (0.050 * coarse + 0.026 * swirl) * calm_at_poles + 0.05 * exp(-spot * spot / 0.07) * sign(s.z + 0.37);
    float bands = 0.5 + 0.5 * sin(latitude * 21.0 + 1.9 * sin(latitude * 6.0 + 0.7));
    float fine = 0.5 + 0.5 * sin(latitude * 71.0 + 4.0 * swirl);
    vec3 c = mix(vec3(0.47, 0.365, 0.285), vec3(0.81, 0.755, 0.675), smoothstep(0.10, 0.80, bands * 0.80 + 0.20 * fine));
    c *= 0.95 + 0.55 * swirl + 0.25 * coarse;
    c = mix(c, vec3(0.80, 0.75, 0.68), 0.55 * smoothstep(0.38, 0.29, spot));
    c = mix(c, vec3(0.60, 0.39, 0.30) * (1.0 + 0.5 * swirl), 0.85 * smoothstep(0.28, 0.19, spot));
    return mix(c, vec3(0.47, 0.465, 0.46) * (1.0 + 0.5 * swirl), smoothstep(0.70, 0.98, abs(s.z)));
}

vec3 saturn(vec3 s) {
    float drift = rough(vec3(s.xy * 1.6, s.z * 18.0)) - 0.5, latitude = s.z + 0.02 * drift;
    float bands = 0.5 + 0.5 * sin(latitude * 17.0 + 1.2 * sin(latitude * 7.0)) * (0.8 + 0.6 * drift) + 0.10 * sin(latitude * 83.0);
    return (0.97 + 0.16 * drift) * mix(vec3(0.66, 0.575, 0.445), vec3(0.80, 0.735, 0.610), bands) * mix(1.0, 0.80, smoothstep(0.6, 1.0, abs(s.z)));
}

vec3 venus(vec3 s) {
    float veil = rough(vec3(s.xy * 1.6, s.z * 3.6 + 0.8 * abs(s.x)));
    return mix(vec3(0.70, 0.62, 0.48), vec3(0.86, 0.81, 0.70), smoothstep(0.32, 0.68, veil));
}

vec3 uranus(vec3 s) { return mix(vec3(0.58, 0.69, 0.71), vec3(0.70, 0.77, 0.77), smoothstep(0.2, 1.0, abs(s.z))); }

vec3 neptune(vec3 s) {
    float streaks = smoothstep(0.60, 0.80, rough(vec3(s.xy * 2.0, s.z * 14.0) + 9.0));
    return mix(vec3(0.31, 0.39, 0.51), vec3(0.43, 0.51, 0.61), 0.5 + 0.5 * sin(s.z * 9.0)) + 0.18 * streaks;
}

vec3 albedo(vec3 s) {
    switch (body) {
    case MERCURY: return rocky(s, vec3(0.30, 0.28, 0.26), vec3(0.56, 0.52, 0.47), 2.6);
    case VENUS: return venus(s);
    case EARTH: return earth(s);
    case MARS: return mars(s);
    case JUPITER: return jupiter(s);
    case SATURN: return saturn(s);
    case URANUS: return uranus(s);
    case NEPTUNE: return neptune(s);
    default: return rocky(s + 2.0, vec3(0.34, 0.34, 0.34), vec3(0.62, 0.61, 0.59), 1.7);
    }
}

float between(float r, float from, float to, float blur) {
    return clamp((r - from) / blur + 0.5, 0.0, 1.0) * clamp((to - r) / blur + 0.5, 0.0, 1.0);
}

float ring_opacity(float r, float pixel) {
    float blur = max(pixel, 0.012);
    float inner = 0.28 * between(r, 1.26, 1.53, max(blur, 0.05));
    float bright = 0.90 * between(r, 1.53, 1.95, blur);
    float outer = 0.62 * between(r, 2.025, 2.27, blur) * (1.0 - 0.6 * between(r, 2.203, 2.217, blur) * min(0.014 / blur, 1.0));
    float grooves = 0.80 + 0.40 * (noise(vec3(r * 42.0, 0.5, 0.5)) - 0.5) * clamp(0.024 / pixel - 0.5, 0.0, 1.0);
    return (inner + bright + outer) * grooves;
}

vec4 rings(vec2 p, vec3 pole) {
    float tilt = abs(pole.z) < 0.012 ? 0.012 * (pole.z < 0.0 ? -1.0 : 1.0) : pole.z;
    float z = -dot(p, pole.xy) / tilt;
    vec3 at = vec3(p, z);
    float r = length(at), distance_from_middle = length(p);
    vec2 slope = (p - pole.xy * z / tilt) / max(r, 1e-3);
    float pixel = length(slope) / radius_in_pixels;
    if (r < 1.1 || r > 2.32 + pixel) return vec4(0.0);
    float front = distance_from_middle < 1.0 ? z - sqrt(1.0 - distance_from_middle * distance_from_middle) : 1.0;
    if (front < 0.0) return vec4(0.0);
    float along = dot(at, to_sun);
    float behind_planet = along < 0.0 ? smoothstep(1.03 + pixel, 0.97 - pixel, length(at - along * to_sun)) : 0.0;
    float opacity = ring_opacity(r, pixel);
    vec3 ice = mix(vec3(0.58, 0.52, 0.43), vec3(0.79, 0.74, 0.65), smoothstep(1.45, 1.75, r));
    bool lit_side_seen = dot(pole, to_sun) * pole.z > 0.0;
    vec3 night = ice * (lit_side_seen ? 0.88 : 0.42) * (1.0 - 0.94 * behind_planet);
    vec3 day = mix(PAPER, ice, 0.55) * (1.0 - 0.38 * behind_planet);
    float off_edge = min(abs(r - 2.265), min(abs(r - 1.535), min(abs(r - 1.945), abs(r - 2.028))));
    float room_for_ink = clamp(0.055 / pixel, 0.0, 1.0);
    float outline = 0.55 * room_for_ink * clamp(1.1 - off_edge / pixel, 0.0, 1.0);
    vec4 inked = mix(vec4(day, 1.0) * opacity, vec4(INK, 1.0), outline);
    return mix(vec4(night, 1.0) * opacity, inked, iLight);
}

float shadow_of_rings(vec3 n, vec3 pole) {
    float t = -dot(n, pole) / dot(to_sun, pole);
    return t > 0.0 ? 1.0 - 0.75 * ring_opacity(length(n + t * to_sun), 2.0 / radius_in_pixels) : 1.0;
}

vec4 sun(float r, vec3 n, float cover) {
    float grains = rough(surface_from_frame * n * 6.0) - 0.5;
    vec3 disc = mix(vec3(0.90, 0.62, 0.38), vec3(1.0, 0.955, 0.86), pow(n.z, 0.7)) + 0.10 * grains * n.z;
    disc *= mix(0.55, 1.0, min(param_sun, 1.0));
    vec3 wash = mix(vec3(0.925, 0.800, 0.580), vec3(0.965, 0.900, 0.750), n.z);
    float outline = smoothstep(1.6, 0.6, abs(1.0 - r) * radius_in_pixels);
    float soft_cover = smoothstep(1.0, 0.93, r);
    return mix(vec4(disc, 1.0) * soft_cover, vec4(mix(wash, INK, 0.6 * outline), 1.0) * cover, iLight);
}

vec3 in_sunlight(vec3 surface, vec3 n, float light, float r) {
    bool small = body <= MARS || body == MOON;
    float starlight = (small ? 0.13 : 0.065) * (0.55 + 0.45 * n.z);
    vec3 color = surface * (starlight + 0.92 * light);
    if (body != VENUS && body != EARTH) return color;
    vec3 air = body == EARTH ? vec3(0.42, 0.60, 0.82) : vec3(0.90, 0.80, 0.62);
    color += 0.30 * air * pow(1.0 - n.z, 3.0) * smoothstep(-0.15, 0.5, light);
    float sun_behind = smoothstep(0.35, 0.95, -to_sun.z);
    float toward_sun = 0.5 + 0.5 * dot(place / max(r, 1e-3), normalize(to_sun.xy + 1e-5));
    float thickness = max(1.3, 0.045 * radius_in_pixels);
    float edge = exp(-max(1.0 - r, 0.0) * radius_in_pixels / thickness);
    return color + air * edge * sun_behind * (0.30 + 0.70 * toward_sun * toward_sun);
}

vec3 in_ink(vec3 surface, vec3 s, float light, float r) {
    vec3 wash = mix(PAPER, surface, 0.50) * mix(0.80, 1.05, light);
    float rows = 1.0 / clamp(5.5 / radius_in_pixels, 0.03, 0.5);
    float latitude = asin(clamp(s.z, -1.0, 1.0));
    float row = abs(fract(latitude * rows) - 0.5) / rows * radius_in_pixels;
    float tone = 0.55 * (1.0 - light) * smoothstep(1.45, 0.75, abs(latitude));
    float drawn = clamp(0.5 * tone / rows * radius_in_pixels - row + 0.5, 0.0, 1.0) * step(0.02, tone);
    float outline = smoothstep(1.7, 0.7, abs(1.0 - r) * radius_in_pixels);
    return mix(wash, INK, max(0.30 * mix(tone, drawn, smoothstep(9.0, 22.0, radius_in_pixels)), 0.80 * outline));
}

void main() {
    float r = length(place), cover = clamp((1.0 - r) * radius_in_pixels + 0.5, 0.0, 1.0);
    vec3 n = vec3(place, sqrt(max(1.0 - r * r, 0.0)));
    if (r > 1.0) n = vec3(place / r, 0.0);
    if (body == SUN) {
        color = sun(r, n, cover);
        return;
    }
    vec3 pole = vec3(surface_from_frame[0].z, surface_from_frame[1].z, surface_from_frame[2].z);
    color = vec4(0.0);
    if (cover > 0.0) {
        vec3 s = surface_from_frame * n;
        bool made_of_gas = body >= JUPITER && body <= NEPTUNE;
        float light = smoothstep(made_of_gas ? -0.12 : -0.05, 1.0, dot(n, to_sun));
        if (body == SATURN) light *= shadow_of_rings(n, pole);
        vec3 surface = albedo(s);
        vec3 shaded = vec3(0.0);
        if (iLight < 1.0) shaded += (1.0 - iLight) * in_sunlight(surface, n, light, r);
        if (iLight > 0.0) shaded += iLight * in_ink(surface, s, light, r);
        color = vec4(shaded, 1.0) * cover;
    }
    if (body == SATURN) {
        vec4 ring = rings(place, pole);
        color = ring + color * (1.0 - ring.a);
    }
}
