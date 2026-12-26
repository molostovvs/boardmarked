const float TAU = 6.2831853, LOOP_SECONDS = 1800.0;
const float HORIZON = 0.30, FOCAL_LENGTH = 1.9, CAMERA_HEIGHT = 1.0;
const float NEAREST = 0.8, FARTHEST = 90.0, ROWS_THIN_OUT = 0.6, MAP_MARGIN = 1.12;
const vec2 TO_LIGHT = vec2(0.768, 0.640);
const float HIGHEST = 0.62, LOWEST = -0.65, SOFTNESS = 0.016, DENSITY = 90.0;
const float LIGHT_CLIMB = 0.25, GRAZING_CLIMB = 0.13;
float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

vec4 hash_of_products(uvec2 columns, uint row) {
    uvec4 n = (columns.xyxy ^ uvec4(uvec2(row), uvec2(row + 3812015801u))) * 1597334673u;
    n ^= n >> 15;
    return vec4(n * 2246822519u >> 8) / 16777216.0;
}

vec4 hash_of_corners(ivec2 columns, int row) { return hash_of_products(uvec2(columns) * 1597334673u, uint(row) * 3812015801u); }

vec4 hash_of_corners(ivec2 cell) {
    uvec2 products = uvec2(cell) * uvec2(1597334673u, 3812015801u);
    return hash_of_products(products.x + uvec2(0u, 1597334673u), products.y);
}

float smooth_noise(float x, int row) {
    float f = fract(x);
    int column = int(floor(x));
    return mix(hash(ivec2(column, row)), hash(ivec2(column + 1, row)), f * f * (3.0 - 2.0 * f));
}

float smooth_noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec4 corners = hash_of_corners(cell);
    vec2 across = mix(corners.xz, corners.yw, f.x);
    return mix(across.x, across.y, f.y);
}

float distance_of_row(float row) {
    return pow(mix(pow(NEAREST, -ROWS_THIN_OUT), pow(FARTHEST, -ROWS_THIN_OUT), row), -1.0 / ROWS_THIN_OUT);
}

float half_width_of_map() { return iResolution.x / iResolution.y * MAP_MARGIN; }

vec2 ground_of_map(vec2 uv) {
    float z = distance_of_row(uv.y);
    return vec2((uv.x * 2.0 - 1.0) * half_width_of_map() * z / FOCAL_LENGTH, z);
}

float row_of_thinned_out(float thinned_out) {
    float near = pow(NEAREST, -ROWS_THIN_OUT), far = pow(FARTHEST, -ROWS_THIN_OUT);
    return (thinned_out - near) / (far - near);
}

vec2 map_of_ground(vec2 place) {
    return vec2(place.x / place.y * FOCAL_LENGTH / half_width_of_map() * 0.5 + 0.5, row_of_thinned_out(pow(place.y, -ROWS_THIN_OUT)));
}

float haze(float distance_) { return 1.0 - exp(-distance_ / 32.0); }

vec3 sky(vec2 p) {
    float up = max(p.y - HORIZON, 0.0), toward_light = exp(-0.45 * max(2.2 - p.x, 0.0));
    vec3 night = mix(vec3(0.017, 0.023, 0.037), param_color * vec3(0.21, 0.24, 0.285), exp(-2.3 * up) * (0.5 + 0.5 * toward_light));
    vec3 morning = mix(mix(vec3(0.97), param_color, 0.42), vec3(0.965, 0.95, 0.925), exp(-2.2 * up));
    morning = mix(morning, param_warmth, 0.55 * exp(-3.2 * up) * toward_light);
    return mix(night, morning, iLight);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
