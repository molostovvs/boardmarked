layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 look;
layout(location = 2) flat in ivec2 kind;
layout(location = 0) out vec4 needles_snow_mist;

const int TRUNK = 0, TWIG = 1, SNOW = 2, MOUND = 3;

float needles() {
    float along = place.x * 0.5 + 0.5, pixels = look.w;
    float row = along * (7.0 + float(kind.y & 7) + 3.0 * along) - 0.9 * abs(place.y) + (place.y > 0.0 ? 40.5 : 0.0), barb = fract(row + 0.35 * sin(row * 2.3 + float(kind.y & 63)));
    float long_needle = 0.30 + 0.70 * hash(ivec2(int(row), kind.y));
    float edge = (0.30 + 0.70 * long_needle * (1.0 - 0.8 * barb)) * sqrt(max(1.0 - along, 0.0)) * smoothstep(-0.05, 0.25, along);
    return clamp((edge - abs(place.y)) * pixels / 1.8 + 0.5, 0.0, 1.0) * look.z;
}

float snow_pad(out float lit) {
    vec2 grains = place * vec2(4.0, 2.2) + float(kind.y & 1023);
    float lumps = 0.65 * smooth_noise(grains) + 0.35 * smooth_noise(grains * 3.1);
    float radius = length(place) + (place.y > 0.0 ? 0.22 : 0.62) * lumps;
    lit = smoothstep(-0.70, 0.45, place.y + 0.7 * (lumps - 0.5));
    return clamp((1.0 - radius) * look.w / 2.2, 0.0, 1.0) * look.z;
}

void main() {
    float alpha, snow = 0.0, haze = look.x;
    if (kind.x == TWIG) {
        alpha = needles();
    } else if (kind.x == SNOW) {
        float lit;
        alpha = snow_pad(lit);
        snow = look.x * mix(0.52, 1.0, lit);
        haze = 0.22 * (1.0 - lit);
    } else if (kind.x == MOUND) {
        float inside = max(1.0 - dot(place, place), 0.0);
        alpha = inside * inside * (2.0 - inside);
        snow = 0.38;
        haze = 0.50;
    } else {
        float up = place.x * 0.5 + 0.5;
        alpha = clamp((mix(1.0, 0.15, up) - abs(place.y)) * look.w + 0.5, 0.0, 1.0);
        snow = 0.55 * smoothstep(0.35, 0.75, smooth_noise(vec2(place.x * 60.0, place.y * 1.5 + 9.0)) - 0.35 * place.y);
        haze = 0.10 + 0.10 * hash(ivec2(int(place.y * 9.0 + 20.0), 5));
    }
    float near = 1.0 - look.y;
    vec3 weights = vec3(max(1.0 - snow - haze, 0.0) * near, snow * near, 0.0);
    weights.z = 1.0 - weights.x - weights.y;
    needles_snow_mist = vec4(weights, 1.0) * alpha;
}
