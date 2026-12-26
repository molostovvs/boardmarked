const int MASSIFS = 8, ARETES = 24;
const float VALLEY = -1.0, SADDLE_DIRECTION = 0.52;
const ivec2 SHEETS = ivec2(2, 4);

struct Massif { vec4 area; float steepness, roughness; int first, end; };
struct Arete { vec3 from, to; };

const Massif MASSIF[MASSIFS] = Massif[](
    Massif(vec4(-200.0, 200.0, 50.0, 74.0), 0.55, 3.8, 0, 4),
    Massif(vec4(-200.0, 200.0, 28.0, 42.0), 0.60, 1.9, 4, 7),
    Massif(vec4(-18.0, -3.0, 14.5, 23.0), 0.70, 0.65, 7, 10),
    Massif(vec4(-1.2, 9.0, 12.0, 18.0), 0.70, 0.55, 10, 12),
    Massif(vec4(-6.4, 0.9, 6.6, 11.6), 0.85, 0.42, 12, 15),
    Massif(vec4(-1.4, 10.0, 3.3, 8.8), 1.10, 0.50, 15, 20),
    Massif(vec4(-1.7, 0.4, 3.3, 5.1), 0.95, 0.26, 20, 21),
    Massif(vec4(-7.0, -0.6, 2.0, 4.6), 1.25, 0.24, 21, 24));

const Arete ARETE[ARETES] = Arete[](
    Arete(vec3(-75.0, 62.0, 3.6), vec3(-34.0, 60.0, 5.2)), Arete(vec3(-34.0, 60.0, 5.2), vec3(-4.0, 63.0, 0.9)),
    Arete(vec3(8.0, 63.0, 1.0), vec3(37.0, 60.0, 5.4)), Arete(vec3(37.0, 60.0, 5.4), vec3(90.0, 62.0, 2.0)),
    Arete(vec3(-60.0, 36.0, 2.4), vec3(-22.0, 34.0, 2.2)), Arete(vec3(-22.0, 34.0, 2.2), vec3(-9.0, 36.0, 0.2)),
    Arete(vec3(17.0, 35.0, 0.6), vec3(42.0, 34.0, 2.6)),
    Arete(vec3(-15.0, 19.5, 0.7), vec3(-10.5, 19.0, 2.0)), Arete(vec3(-10.5, 19.0, 2.0), vec3(-6.0, 20.0, 0.3)),
    Arete(vec3(-10.5, 19.0, 2.0), vec3(-10.0, 16.8, 0.0)),
    Arete(vec3(1.2, 15.5, 0.5), vec3(3.4, 15.0, 1.35)), Arete(vec3(3.4, 15.0, 1.35), vec3(7.0, 15.6, 0.1)),
    Arete(vec3(-4.6, 9.4, 0.35), vec3(-2.7, 9.2, 1.15)), Arete(vec3(-2.7, 9.2, 1.15), vec3(-0.9, 9.8, 0.15)),
    Arete(vec3(-2.7, 9.2, 1.15), vec3(-2.3, 8.1, 0.0)),
    Arete(vec3(0.9, 6.7, 0.10), vec3(2.1, 6.2, 1.20)), Arete(vec3(2.1, 6.2, 1.20), vec3(3.35, 6.4, -0.05)),
    Arete(vec3(3.35, 6.4, -0.05), vec3(5.1, 6.1, 1.95)), Arete(vec3(5.1, 6.1, 1.95), vec3(8.8, 6.6, 1.1)),
    Arete(vec3(5.1, 6.1, 1.95), vec3(4.6, 4.7, 0.1)),
    Arete(vec3(-0.95, 4.3, 0.12), vec3(-0.45, 4.1, 0.24)),
    Arete(vec3(-6.0, 3.9, 1.7), vec3(-3.35, 3.3, 0.85)), Arete(vec3(-3.35, 3.3, 0.85), vec3(-1.9, 3.55, 0.05)),
    Arete(vec3(-3.35, 3.3, 0.85), vec3(-2.9, 2.6, 0.05)));

float below_arete(float distance_, float height, float steepness) { return VALLEY + height * exp(-1.35 * steepness * distance_ / max(height, 0.2)); }

vec3 nearest_on_arete(vec2 place, Arete a) {
    vec2 along = a.to.xy - a.from.xy, away = place - a.from.xy;
    float t = clamp(dot(away, along) / dot(along, along), 0.0, 1.0);
    return vec3(length(away - t * along), mix(a.from.z, a.to.z, t * mix(1.0, t * (3.0 - 2.0 * t), 0.35)) - VALLEY, t * length(along));
}

float broad_ground(vec2 place) {
    float top = VALLEY;
    for (int i = 0; i < MASSIFS; i++) {
        Massif m = MASSIF[i];
        if (place.x < m.area.x || place.x > m.area.y || place.y < m.area.z || place.y > m.area.w) continue;
        for (int k = m.first; k < m.end; k++) {
            vec3 near = nearest_on_arete(place, ARETE[k]);
            top = max(top, below_arete(near.x, near.y, m.steepness));
        }
    }
    return top;
}

vec2 seen_columns(Massif m) {
    float aspect = iResolution.x / iResolution.y;
    float left = min(m.area.x / m.area.z, m.area.x / m.area.w), right = max(m.area.y / m.area.z, m.area.y / m.area.w);
    return clamp(vec2(left, right) * FOCAL_LENGTH, -aspect, aspect) / FOCAL_LENGTH;
}

vec2 place_on_sheet(int massif, vec2 on_sheet) {
    vec2 columns = seen_columns(MASSIF[massif]);
    float z = mix(MASSIF[massif].area.w, MASSIF[massif].area.z, on_sheet.y);
    return vec2(mix(columns.x, columns.y, on_sheet.x) * z, z);
}

vec2 sheet_of_place(int massif, vec2 place) {
    vec2 columns = seen_columns(MASSIF[massif]), depth = MASSIF[massif].area.wz;
    return vec2((place.x / place.y - columns.x) / (columns.y - columns.x), (place.y - depth.x) / (depth.y - depth.x));
}

vec2 texture_of_sheet(int massif, vec2 on_sheet, vec2 resolution) {
    vec2 half_texel = 0.5 * vec2(SHEETS) / resolution;
    return (vec2(massif % SHEETS.x, massif / SHEETS.x) + clamp(on_sheet, half_texel, 1.0 - half_texel)) / vec2(SHEETS);
}
