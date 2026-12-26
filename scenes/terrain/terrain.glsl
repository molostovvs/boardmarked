const float TAU = 6.2831853, GOLDEN_ANGLE = 2.3999632, LOOP_SECONDS = 1800.0;
const float CAMERA_HEIGHT = 11.0, ZOOM = 1.0417, HORIZON_ABOVE_TOP = 0.18, VIEW_CENTER = 0.45;
const vec2 VIEW_DIRECTION = vec2(sin(0.2269), cos(0.2269));
const float ROWS = 226.0, NEAREST = 5.0, FARTHEST = 100.0, ROWS_WIDEN_WITH_DISTANCE = 0.45;
const float LINE_WIDTH = 2.0 / 1440.0;
const vec3 LAMP = normalize(vec3(-0.55, 0.45, 0.70));

struct Swell { float size, height; vec2 speed; float seed; };
const Swell LONG = Swell(6.6, 2.66, vec2(0.20, -0.84), 1.0);
const Swell MIDDLE = Swell(3.3, 1.6, vec2(-0.32, -0.60), 2.0);
const Swell SHORT = Swell(1.56, 0.85, vec2(0.28, -0.32), 3.0);
const Swell CREASE = Swell(2.7, 1.0, vec2(-0.10, -0.72), 4.0);
const Swell CLOUDS = Swell(2.2, 1.0, vec2(0.60, -0.24), 5.0);

struct Ground { float height; vec2 slope; };

Ground waves(vec2 p, Swell s) {
    const int WAVES = 8;
    Ground sum = Ground(0.0, vec2(0.0));
    for (int i = 0; i < WAVES; i++) {
        float n = float(i) + 0.5, direction = (n + s.seed * 11.3) * GOLDEN_ANGLE;
        float frequency = mix(0.3, 1.6, fract(n * 0.618 + s.seed * 0.37)) / s.size;
        vec2 wave = vec2(cos(direction), sin(direction)) * frequency;
        float whole_turns = round(dot(wave, s.speed) * LOOP_SECONDS / TAU);
        float phase = dot(wave, p) - fract(whole_turns * iTime / LOOP_SECONDS) * TAU + n * n * 1.7 + s.seed * 2.1;
        sum.height += sin(phase);
        sum.slope += cos(phase) * wave;
    }
    float amplitude = s.height * sqrt(2.0 / float(WAVES));
    return Ground(sum.height * amplitude, sum.slope * amplitude);
}

const float ROUNDNESS_OF_RIDGES = 0.7, HEIGHT_OF_RIDGES = 4.6;

Ground ridges_where_zero(Ground g) {
    float distance_ = sqrt(g.height * g.height + ROUNDNESS_OF_RIDGES), rise = max(1.0 - 0.5 * distance_, 0.0);
    return Ground(HEIGHT_OF_RIDGES * rise * rise * rise, -1.5 * HEIGHT_OF_RIDGES * rise * rise * g.height / distance_ * g.slope);
}

struct Point { vec2 screen; float line, line_spacing, line_light, ground_light, clearness, facing; };

Point point_of_terrain(float across, float row) {
    float near = pow(NEAREST, ROWS_WIDEN_WITH_DISTANCE), far = pow(FARTHEST, ROWS_WIDEN_WITH_DISTANCE);
    float curve = mix(near, far, row / ROWS), forward = pow(curve, 1.0 / ROWS_WIDEN_WITH_DISTANCE);
    float forward_per_line = float(param_spacing) * forward / curve / ROWS_WIDEN_WITH_DISTANCE * (far - near) / ROWS;
    float tangent = (across - VIEW_CENTER) * iResolution.x / iResolution.y / ZOOM;
    float forward_per_depth = VIEW_DIRECTION.y - tangent * VIEW_DIRECTION.x;
    float sideward_per_depth = VIEW_DIRECTION.x + tangent * VIEW_DIRECTION.y;
    float depth = forward / forward_per_depth;
    vec2 p = vec2(sideward_per_depth * depth, forward);

    Ground a = waves(p, LONG), b = waves(p, MIDDLE), c = waves(p, SHORT), d = ridges_where_zero(waves(p, CREASE));
    float way_out = clamp((forward - 3.0) / 19.0, 0.0, 1.0);
    float calm = param_height * (0.35 + 0.65 * way_out * way_out * (3.0 - 2.0 * way_out));
    float calm_per_forward = param_height * 0.65 * 6.0 * way_out * (1.0 - way_out) / 19.0;
    float hills = a.height + b.height + c.height + d.height + 0.5, height = hills * calm;
    vec2 slope = (a.slope + b.slope + c.slope + d.slope) * calm + vec2(0.0, hills * calm_per_forward);

    float drop = CAMERA_HEIGHT - height, up = 1.0 + HORIZON_ABOVE_TOP - drop * ZOOM / depth;
    if (row == 0.0) up = min(up, 0.0);
    if (row == ROWS) up = max(up, 1.0);

    float facing = dot(slope, vec2(sideward_per_depth, forward_per_depth)) + drop / depth;
    float up_per_line = facing * ZOOM / forward * forward_per_line;
    float up_per_across = (slope.x + drop / depth * VIEW_DIRECTION.x) / forward_per_depth;
    float line_spacing = up_per_line / sqrt(1.0 + up_per_across * up_per_across);

    float lamp = max(dot(normalize(vec3(-slope, 1.0)), LAMP), 0.0);
    float open = clamp(0.5 + 0.03 * a.height + 0.06 * b.height + 0.22 * c.height + 0.3 * (d.height - 0.5), 0.0, 1.0);
    float clearness = exp((8.0 - depth) / 55.0), clouds = waves(p, CLOUDS).height;
    float even = smoothstep(-2.0, 2.0, clouds), pool = smoothstep(-0.4, 1.4, clouds);
    float moonlight = mix(0.7 + 1.1 * even, 0.55 + 2.2 * pool, param_light);
    float hollow = mix(1.0, smoothstep(-0.1, 0.55, open), param_light), ambient = mix(0.22, 0.12, param_light);
    float line_light = 1.5 * smoothstep(0.02, 0.2, facing) * mix(ambient, 1.0, lamp * sqrt(lamp)) * (0.35 + 0.65 * open) * (0.25 + 0.75 * clearness) * (0.55 + 0.45 * open) * hollow * moonlight;
    float ground_light = lamp * lamp * open * clearness * mix(0.10 * lamp * open * even, 0.34 * pool * pool, param_light);
    if (iLight > 0.0) {
        float shade = 1.0 - lamp, crest = smoothstep(0.15, 0.95, open), mist = param_light * smoothstep(-0.6, 1.3, clouds);
        float air = 0.12 + 0.88 * clearness, out_of_mist = 1.0 - 0.75 * mist;
        float line_ink = smoothstep(0.02, 0.2, facing) * (0.10 + 0.50 * crest) * (0.45 + 0.75 * shade) * air * out_of_mist;
        float ink_gathered_at_ridge = 0.25 * smoothstep(0.45, 0.0, facing);
        float wash = crest * (0.08 + 0.52 * shade * shade + ink_gathered_at_ridge) * air * out_of_mist;
        line_light = mix(line_light, line_ink, iLight);
        ground_light = mix(ground_light, wash, iLight);
    }
    return Point(vec2(across, up), row / float(param_spacing), line_spacing, line_light, ground_light, clearness, facing);
}
