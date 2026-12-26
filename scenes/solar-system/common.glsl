const float TAU = 6.2831853, DEGREE = TAU / 360.0;
const int LOOP_SECONDS = 26400, OPENING_MOMENT = 18780;
const float FOCAL_LENGTH = 2.1, NEAR = 0.12;
const float SUN_RADIUS = 0.115, EARTH_RADIUS = 0.040;

const int SUN = 0, MERCURY = 1, VENUS = 2, EARTH = 3, MARS = 4, JUPITER = 5, SATURN = 6, URANUS = 7, NEPTUNE = 8, MOON = 9;
const int BODIES = 10;

struct Orbit { float size; float eccentricity; float inclination; float node; float perihelion; int turns; float start; };

const Orbit ORBIT[8] = Orbit[](
    Orbit(0.62, 0.206, 7.00, 48.3, 77.5, 1368, 0.364),
    Orbit(0.85, 0.007, 3.39, 76.7, 131.6, 536, 0.174),
    Orbit(1.00, 0.017, 0.00, 0.0, 102.9, 330, 0.332),
    Orbit(1.23, 0.093, 1.85, 49.6, 336.0, 175, 0.227),
    Orbit(2.28, 0.048, 1.30, 100.5, 14.3, 28, 0.183),
    Orbit(3.10, 0.054, 2.49, 113.7, 93.1, 11, 0.556),
    Orbit(4.38, 0.047, 0.77, 74.0, 173.0, 4, 0.394),
    Orbit(5.48, 0.009, 1.77, 131.8, 48.1, 2, 0.068));

const float RADIUS[BODIES] = float[](SUN_RADIUS, 0.62 * EARTH_RADIUS, 0.96 * EARTH_RADIUS, EARTH_RADIUS, 0.74 * EARTH_RADIUS,
    3.2 * EARTH_RADIUS, 2.8 * EARTH_RADIUS, 1.95 * EARTH_RADIUS, 1.9 * EARTH_RADIUS, 0.42 * EARTH_RADIUS);

float phase_of(int turns) {
    int seconds = (int(iTime) + OPENING_MOMENT) % LOOP_SECONDS;
    return float((seconds * turns) % LOOP_SECONDS) / float(LOOP_SECONDS) + fract(iTime) * float(turns) / float(LOOP_SECONDS);
}

float wave(int turns, float shift) { return sin(TAU * (phase_of(turns) + shift)); }

vec2 turned(vec2 v, float angle) {
    float c = cos(angle), s = sin(angle);
    return vec2(c * v.x - s * v.y, s * v.x + c * v.y);
}

vec3 random(uint seed) {
    uvec3 v = uvec3(seed, seed * 3u + 11u, seed * 7u + 5u) * 1664525u + 1013904223u;
    for (int i = 0; i < 2; i++) {
        v += v.yzx * v.zxy;
        v ^= v >> 16u;
    }
    return vec3(v) / 4294967296.0;
}

float lattice(ivec3 p) {
    uvec3 q = uvec3(p + 1000) * uvec3(1597334673u, 3812015801u, 2798796415u);
    uint n = (q.x ^ q.y ^ q.z) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}

float noise(vec3 p) {
    ivec3 i = ivec3(floor(p));
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec4 low = vec4(lattice(i), lattice(i + ivec3(1, 0, 0)), lattice(i + ivec3(0, 1, 0)), lattice(i + ivec3(1, 1, 0)));
    vec4 high = vec4(lattice(i + ivec3(0, 0, 1)), lattice(i + ivec3(1, 0, 1)), lattice(i + ivec3(0, 1, 1)), lattice(i + ivec3(1, 1, 1)));
    vec4 along_z = mix(low, high, f.z);
    vec2 along_y = mix(along_z.xy, along_z.zw, f.y);
    return mix(along_y.x, along_y.y, f.x);
}

float rough(vec3 p) { return 0.52 * noise(p) + 0.28 * noise(p * 2.1 + 7.0) + 0.14 * noise(p * 4.3 + 3.0) + 0.06 * noise(p * 8.9 + 5.0); }

float eccentric_anomaly(float mean_anomaly, float eccentricity) {
    float e = mean_anomaly + eccentricity * sin(mean_anomaly);
    for (int i = 0; i < 3; i++) e -= (e - eccentricity * sin(e) - mean_anomaly) / (1.0 - eccentricity * cos(e));
    return e;
}

vec3 on_orbit(Orbit o, float eccentric) {
    vec2 p = o.size * vec2(cos(eccentric) - o.eccentricity, sqrt(1.0 - o.eccentricity * o.eccentricity) * sin(eccentric));
    p = turned(p, (o.perihelion - o.node) * DEGREE);
    vec3 q = vec3(p.x, p.y * cos(o.inclination * DEGREE), p.y * sin(o.inclination * DEGREE));
    q.xy = turned(q.xy, o.node * DEGREE);
    return q;
}

float planet_anomaly(int planet) {
    Orbit o = ORBIT[planet - 1];
    return eccentric_anomaly(TAU * (phase_of(o.turns) + o.start), o.eccentricity);
}

vec3 place_of(int body) {
    if (body == SUN) return vec3(0.0);
    if (body == MOON) {
        float month = TAU * phase_of(1320);
        return on_orbit(ORBIT[EARTH - 1], planet_anomaly(EARTH)) + 0.105 * param_planet_size * vec3(cos(month), sin(month), 0.09 * sin(month + 1.0));
    }
    return on_orbit(ORBIT[body - 1], planet_anomaly(body));
}

struct Camera { vec3 eye; vec3 right; vec3 up; vec3 forward; };

vec2 sun_on_screen() { return vec2(0.32 + 0.26 * wave(13, 0.05), 0.10); }

Camera camera() {
    float around = -TAU * phase_of(18) + 0.5 * wave(41, 0.2) + 0.028;
    float elevation = 0.25 + 0.09 * wave(23, 0.599);
    float distance = 2.75 + 0.85 * wave(17, 0.912);
    Camera c;
    c.eye = distance * vec3(cos(elevation) * cos(around), cos(elevation) * sin(around), sin(elevation));
    c.forward = -normalize(c.eye);
    vec3 right = normalize(cross(c.forward, vec3(0.0, 0.0, 1.0)));
    vec3 up = cross(right, c.forward);
    float roll = 0.13 + 0.05 * wave(19, 0.4);
    c.right = right * cos(roll) + up * sin(roll);
    c.up = up * cos(roll) - right * sin(roll);
    return c;
}

vec3 seen_direction(Camera c, vec3 d) { return vec3(dot(d, c.right), dot(d, c.up), dot(d, c.forward)); }

vec3 seen(Camera c, vec3 p) { return seen_direction(c, p - c.eye); }

vec2 projected(vec3 view) { return FOCAL_LENGTH * view.xy / view.z + sun_on_screen(); }

vec4 clip_from_screen(vec2 p) { return vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0); }

const vec3 GALACTIC_POLE = vec3(-0.8677, 0.0, 0.4970), GALACTIC_CENTER = vec3(-0.055, -0.994, -0.097);

const vec4 NOWHERE = vec4(0.0, 0.0, 0.0, 1.0);

vec2 corner_of_quad(int vertex) { return vec2(vertex & 1, vertex >> 1) * 2.0 - 1.0; }

float pixel_size() { return 2.0 / iResolution.y; }

float line_scale() { return iResolution.y / 1440.0; }

vec4 light_or_ink(vec3 light, vec3 ink, float cover) {
    return mix(vec4(light, 0.0), vec4(ink * cover, cover), iLight);
}

const vec3 PAPER = vec3(0.957, 0.943, 0.910), INK = vec3(0.25, 0.27, 0.31);
