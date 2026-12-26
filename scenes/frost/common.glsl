const float PI = 3.1415927, TAU = 6.2831853, LOOP_SECONDS = 720.0;
const int CYCLES = 4;
const float CYCLE_SECONDS = LOOP_SECONDS / float(CYCLES);
const float GROWTH_SECONDS = 125.0, THAW_BEGINS = 138.0, THAW_ENDS = 180.0;
const float STEPS_OF_GROWTH = 1000.0;
const float CELLS_PER_UNIT = 500.0, PIXELS_PER_CELL = 1.44;
const float LONGEST_CELLS = 160.0, LARGEST_CURVATURE = 0.02;
const int STEM = 0, LIMB = 1, FEATHER = 2, BARB = 3;
const float CELLS_PER_STEP[4] = float[](1.0, 0.72, 0.5, 0.3);
const int CURVED_BRANCHES = 4290, BARBS = 42318;
const vec3 PAPER = vec3(0.945, 0.957, 0.968);

struct Branch { int kind; vec2 base; float heading; float curvature; float length_cells; float birth; float random; bool left; };

int cycle() { return int(iTime / CYCLE_SECONDS) % CYCLES; }
float seconds_of_cycle() { return iTime - floor(iTime / CYCLE_SECONDS) * CYCLE_SECONDS; }
float aspect() { return iResolution.x / iResolution.y; }

float half_pixel() { return 720.0 / iResolution.y; }
float soft_end() { return max(1.0, 2.0 * half_pixel()); }

float random(uint n) {
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return float(n >> 8) / 16777216.0;
}

ivec3 bytes_at(int texel, sampler2D branches) {
    ivec2 size = textureSize(branches, 0);
    return ivec3(round(texelFetch(branches, ivec2(texel % size.x, size.y - 1 - texel / size.x), 0).rgb * 255.0));
}

Branch branch(int number, sampler2D branches) {
    ivec3 place = bytes_at(number * 3, branches), turn = bytes_at(number * 3 + 1, branches), shape = bytes_at(number * 3 + 2, branches);
    Branch b;
    b.base = vec2(place.r << 4 | place.g >> 4, (place.g & 15) << 8 | place.b) / 4095.0 * 2.1 - 0.05;
    b.heading = float(turn.r << 4 | turn.g >> 4) / 4096.0 * TAU;
    b.birth = float((turn.g & 15) << 8 | turn.b) / 4095.0 * STEPS_OF_GROWTH;
    b.curvature = (float(shape.r) / 254.0 * 2.0 - 1.0) * LARGEST_CURVATURE;
    b.length_cells = float(shape.g) / 255.0 * LONGEST_CELLS;
    b.kind = shape.b;
    b.random = random(uint(number) * 4u + uint(cycle()));
    b.left = (number + cycle() / 2) % 2 == 0;
    return b;
}

float thawed(Branch b, vec2 panel) {
    const float SPREAD = 0.35;
    float from_edge = min(panel.x, min(panel.y, 2.0 - panel.y));
    float progress = (seconds_of_cycle() - THAW_BEGINS) / (THAW_ENDS - THAW_BEGINS);
    float turn_of_this = (1.0 - SPREAD) * (1.0 - clamp(from_edge / 0.85, 0.0, 1.0)) + (b.kind <= LIMB ? 0.0 : 0.08) * (b.random - 0.5);
    return clamp((progress - turn_of_this) / SPREAD, 0.0, 1.0);
}

float remaining(Branch b, vec2 panel) {
    float thaw = thawed(b, panel);
    return b.kind == BARB ? 1.0 - smoothstep(0.0, 0.45, thaw) : b.kind == FEATHER ? 1.0 - smoothstep(0.35, 0.8, thaw) : 1.0 - smoothstep(0.55, 1.0, thaw);
}

float step_of_growth() {
    float left = max(1.0 - seconds_of_cycle() / GROWTH_SECONDS, 0.0);
    return (1.0 - left * sqrt(left)) * STEPS_OF_GROWTH;
}

float grown_cells(Branch b) { return clamp((step_of_growth() - b.birth) * CELLS_PER_STEP[b.kind], 0.0, b.length_cells); }

float seen_cells(Branch b) { return grown_cells(b) * (b.kind <= LIMB ? 1.0 : remaining(b, b.base)); }

float fresh_tip(Branch b) {
    const float STEPS_OF_GLOW = 60.0;
    float since_end = step_of_growth() - b.birth - b.length_cells / CELLS_PER_STEP[b.kind];
    return clamp(1.0 - since_end / STEPS_OF_GLOW, 0.0, 1.0);
}

vec2 in_panel(Branch b, float cells) {
    float middle = 0.5 * b.curvature * cells;
    float chord = cells * (1.0 - middle * middle / 6.0);
    return b.base + chord / CELLS_PER_UNIT * vec2(cos(b.heading + middle), sin(b.heading + middle));
}

vec2 on_window(Branch b, vec2 panel) {
    vec2 p = vec2(panel.x - aspect(), panel.y - 1.0);
    if (cycle() % 2 == 1) p.y = -p.y;
    return b.left ? p : vec2(-p.x, p.y);
}

vec2 direction_on_window(Branch b, float cells) {
    vec2 d = vec2(cos(b.heading + b.curvature * cells), sin(b.heading + b.curvature * cells));
    if (cycle() % 2 == 1) d.y = -d.y;
    return b.left ? d : vec2(-d.x, d.y);
}

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float value_noise(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    uint corner = uint(cell.x + 4096) * 8192u + uint(cell.y + 4096);
    return mix(mix(random(corner), random(corner + 8192u), f.x), mix(random(corner + 1u), random(corner + 8193u), f.x), f.y);
}
