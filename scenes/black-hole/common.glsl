const float PI = 3.1415927, TAU = 6.2831853, LOOP_SECONDS = 1200.0;
const float VIEWER_DISTANCE = 70.0, CRITICAL_IMPACT = 5.1961524;
const float LARGEST_ANGLE = 2.0 * PI, LARGEST_IMPACT = 75.0, FINEST_IMPACT = 0.05;
const float FOCAL_LENGTH = 3.5;
const float INNER_EDGE = 4.4, OUTER_EDGE = 36.0, INNERMOST_STABLE = 6.0;

struct View { float impact; vec2 toward; vec3 disk_axis; };
struct Crossing { float radius; vec2 place; float shift; };

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

float impact_scale(float beyond_critical) {
    return sign(beyond_critical) * log(1.0 + abs(beyond_critical) / FINEST_IMPACT);
}

float row_of_impact(float impact) {
    float lowest = impact_scale(-CRITICAL_IMPACT), highest = impact_scale(LARGEST_IMPACT - CRITICAL_IMPACT);
    return (impact_scale(impact - CRITICAL_IMPACT) - lowest) / (highest - lowest);
}

float impact_of_row(float row) {
    float lowest = impact_scale(-CRITICAL_IMPACT), highest = impact_scale(LARGEST_IMPACT - CRITICAL_IMPACT);
    float scaled = mix(lowest, highest, row);
    return CRITICAL_IMPACT + sign(scaled) * (exp(abs(scaled)) - 1.0) * FINEST_IMPACT;
}

vec2 center_of_hole() {
    float a = loop_angle();
    return vec2(0.25 * iResolution.x / iResolution.y + 0.05 * sin(a + 1.0), 0.05 + 0.03 * sin(2.0 * a));
}

mat2 camera_roll() {
    float roll = -0.20 + 0.07 * sin(loop_angle() + 2.6);
    return mat2(cos(roll), -sin(roll), sin(roll), cos(roll));
}

vec3 disk_axis() {
    float tilt = radians(param_tilt) * (1.0 + 0.30 * sin(loop_angle() - 0.4));
    return vec3(0.0, cos(tilt), sin(tilt));
}

vec2 plane_from_screen(vec2 p) { return camera_roll() * (p - center_of_hole()) / (FOCAL_LENGTH * param_size); }
vec2 screen_from_plane(vec2 p) { return p * camera_roll() * FOCAL_LENGTH * param_size + center_of_hole(); }

float impact_at(float off_axis) {
    return VIEWER_DISTANCE / sqrt(1.0 - 2.0 / VIEWER_DISTANCE) * off_axis / sqrt(1.0 + off_axis * off_axis);
}

View view_through(vec2 plane, vec3 axis) {
    float off_axis = max(length(plane), 1e-6);
    return View(impact_at(off_axis), plane / off_axis, axis);
}

float redshift(float radius, View v) {
    float orbit = pow(radius, -1.5);
    return sqrt(max(1.0 - 3.0 / radius, 0.0)) / (1.0 + orbit * v.impact * v.toward.x * v.disk_axis.y);
}

Crossing crossing(View v, int order, sampler2D paths) {
    float angle = atan(v.disk_axis.z, -v.toward.y * v.disk_axis.y);
    vec2 uv = vec2((angle + float(order) * PI) / LARGEST_ANGLE, row_of_impact(v.impact));
    float side = order == 0 ? 1.0 : -1.0;
    Crossing c;
    c.radius = 1.0 / max(textureLod(paths, uv, 0.0).r, 1e-3);
    c.place = side * vec2(sin(angle) * v.toward.x, cos(angle) * v.disk_axis.y - sin(angle) * v.toward.y * v.disk_axis.z);
    c.shift = redshift(c.radius, v);
    return c;
}

float smooth_amount(float radius) {
    float outer = 1.0 - smoothstep(0.30, 1.0, radius / OUTER_EDGE);
    return smoothstep(INNER_EDGE, 6.8, radius) * outer * outer;
}

float heat(Crossing c) { return pow(INNERMOST_STABLE / c.radius, 1.7) * pow(c.shift, 3.0); }

uint hashed(uvec2 q) {
    q *= uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return n * 2246822519u;
}

float slope_at(int column, int row, int seed, vec2 d) {
    uint h = hashed(uvec2(column + 4096, row * 1024 + seed));
    return dot(vec2(h >> 16, h & 65535u) / 32768.0 - 1.0, d);
}

float noise(float outward, float turns, int around, int seed) {
    vec2 p = vec2(outward, fract(turns) * float(around)), f = fract(p);
    int column = int(floor(outward)), row = int(p.y) % around, next = (row + 1) % around;
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return 1.7 * mix(
        mix(slope_at(column, row, seed, f), slope_at(column + 1, row, seed, f - vec2(1, 0)), u.x),
        mix(slope_at(column, next, seed, f - vec2(0, 1)), slope_at(column + 1, next, seed, f - vec2(1, 1)), u.x), u.y);
}
