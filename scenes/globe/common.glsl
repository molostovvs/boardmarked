const float TAU = 6.2831853, LOOP_SECONDS = 5760.0;
const float TURNS_OF_EARTH = 8.0, TURNS_OF_CLOUDS = 9.0;
const float CAMERA_DISTANCE = 4.0, GLOBE_RADIUS = 2.0;
const vec2 GLOBE_CENTER = vec2(0.42, -1.16);
const float LATITUDE_BELOW_CAMERA = 0.14, ROLL = 0.24;
const float FIRST_LONGITUDE = 0.6;
const vec3 SUN = normalize(vec3(0.88, -0.02, -0.42));
const float SOUTH_EDGE = -0.41887902, NORTH_EDGE = 1.50098316;

const float APPARENT_RADIUS = 1.0 / sqrt(CAMERA_DISTANCE * CAMERA_DISTANCE - 1.0);

float loop_angle() { return TAU * iTime / LOOP_SECONDS; }

vec2 turned(vec2 v, float angle) {
    float c = cos(angle), s = sin(angle);
    return vec2(c * v.x - s * v.y, s * v.x + c * v.y);
}

float longitude_below_camera() { return FIRST_LONGITUDE - TURNS_OF_EARTH * loop_angle(); }

vec3 earth_from_view(vec3 p) {
    p.xy = turned(p.xy, ROLL);
    p.yz = turned(p.yz, -LATITUDE_BELOW_CAMERA);
    return p;
}

vec3 view_from_earth(vec3 p) {
    p.yz = turned(p.yz, LATITUDE_BELOW_CAMERA);
    p.xy = turned(p.xy, -ROLL);
    return p;
}

float hash(ivec2 p) {
    uvec2 q = uvec2(p) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n * 2246822519u >> 8) / 16777216.0;
}
