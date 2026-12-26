const float MAP_REACH_DEGREES = 3.0;
const float DEGREE = TAU / 360.0;
const vec4 LIGHTS_SIZE = vec4(1440.0, 2.0, 1444.0, 4.0);

struct Ground { float coast; float relief; float clouds; float cloud_slope; float cities; float glow; float latitude; float longitude; };

vec2 map_place(float longitude, float latitude) {
    return vec2(longitude / TAU + 0.5, (latitude - SOUTH_EDGE) / (NORTH_EDGE - SOUTH_EDGE));
}

float city_lights(vec2 place) {
    float strip = fract(place.x) * LIGHTS_SIZE.w;
    vec4 strips = texture(iChannel1, vec2((fract(strip) * LIGHTS_SIZE.x + LIGHTS_SIZE.y) / LIGHTS_SIZE.z, place.y));
    float root = strips[int(strip)];
    return root * root;
}

float glow_of_cities(vec2 place) {
    const float BRIGHTEST = 0.6;
    float root = texture(iChannel2, place).r;
    return BRIGHTEST * root * root;
}

float cloud_noise(vec3 p) {
    ivec3 i = ivec3(floor(p));
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    ivec2 a = i.xy + 57 * i.z, b = a + 57;
    float low = mix(mix(hash(a), hash(a + ivec2(1, 0)), f.x), mix(hash(a + ivec2(0, 1)), hash(a + ivec2(1, 1)), f.x), f.y);
    float high = mix(mix(hash(b), hash(b + ivec2(1, 0)), f.x), mix(hash(b + ivec2(0, 1)), hash(b + ivec2(1, 1)), f.x), f.y);
    return mix(low, high, f.z);
}

float cloud_cover(vec2 place) { return texture(iChannel0, place).b; }

Ground ground_at(vec3 view_normal) {
    vec3 n = earth_from_view(view_normal);
    Ground g;
    g.latitude = asin(clamp(n.y, -1.0, 1.0));
    float from_middle = atan(n.x, n.z);
    g.longitude = from_middle + longitude_below_camera();
    vec2 place = map_place(g.longitude, g.latitude);
    vec4 map = texture(iChannel0, place);
    g.coast = (map.r * 255.0 - 128.0) / 127.0 * MAP_REACH_DEGREES;
    g.relief = map.g;
    float drift = (TURNS_OF_CLOUDS - TURNS_OF_EARTH) * loop_angle();
    vec2 above = vec2(place.x - drift / TAU + 0.3, place.y);
    vec3 moving = vec3(turned(n.xz, TURNS_OF_CLOUDS * loop_angle()), n.y);
    float detail = 0.6 * cloud_noise(moving * 95.0) + 0.4 * cloud_noise(moving * 230.0) - 0.5;
    float shrink = max(cos(g.latitude), 0.12);
    vec3 sun = earth_from_view(SUN), east = vec3(n.z, 0.0, -n.x) / max(length(n.xz), 0.05);
    vec2 sunward = vec2(dot(sun, east) / (TAU * shrink), dot(sun, cross(n, east)) / (NORTH_EDGE - SOUTH_EDGE));
    float cover = cloud_cover(above);
    g.cloud_slope = cover - cloud_cover(above + 0.007 * sunward);
    g.clouds = clamp((cover + 0.55 * detail * cover * (1.3 - cover)) * param_clouds, 0.0, 1.0);
    g.glow = glow_of_cities(place);
    g.cities = city_lights(place);
    return g;
}

float star_light(vec2 pixel) {
    const float CELL = 62.0;
    vec2 cell = floor(pixel / CELL);
    ivec2 id = ivec2(cell) + 300;
    vec2 center = (cell + 0.1 + 0.8 * vec2(hash(id), hash(id + 400))) * CELL;
    vec2 d = pixel - center;
    return pow(hash(id + 800), 6.0) * exp(-dot(d, d) / 1.5);
}

vec3 night_sky(vec2 fragCoord, float above_limb, vec3 limb) {
    float sunlit = smoothstep(-0.42, 0.45, dot(limb, SUN));
    float low = exp(-above_limb / 0.006), high = exp(-above_limb / 0.022);
    vec3 air = sunlit * sunlit * (vec3(0.50, 0.55, 0.58) * low + vec3(0.09, 0.19, 0.34) * high);
    float glow = exp(-pow((above_limb - 0.011) / 0.004, 2.0));
    air += vec3(0.030, 0.042, 0.036) * glow + vec3(0.020, 0.032, 0.052) * high;
    vec3 stars = vec3(0.62, 0.66, 0.72) * star_light(fragCoord * 1440.0 / iResolution.y) * smoothstep(0.01, 0.06, above_limb);
    return vec3(0.010, 0.012, 0.018) + stars + air;
}

vec3 night_earth(Ground g, vec3 n, float facing, float pixel_degrees) {
    float land = smoothstep(-pixel_degrees, pixel_degrees, g.coast);
    float sun = dot(n, SUN);
    float day = smoothstep(-0.02, 0.55, sun);
    float moon = 0.35 + 0.65 * max(dot(n, normalize(vec3(-0.5, 0.5, 0.7))), 0.0);
    vec3 sea_night = vec3(0.012, 0.020, 0.034), land_night = mix(vec3(0.026, 0.032, 0.040), vec3(0.135, 0.148, 0.165), g.relief * g.relief);
    vec3 night = mix(sea_night, land_night, land) * moon;
    night = mix(night, vec3(0.105, 0.118, 0.138) * moon, 0.75 * g.clouds);
    vec3 sea_day = vec3(0.045, 0.095, 0.150), land_day = mix(vec3(0.10, 0.11, 0.08), vec3(0.46, 0.40, 0.31), g.relief);
    vec3 sunlight = mix(vec3(1.0, 0.52, 0.30), vec3(1.0, 0.96, 0.90), smoothstep(0.0, 0.35, sun));
    vec3 daylight = mix(mix(sea_day, land_day, land), vec3(0.66, 0.68, 0.70) * clamp(1.0 + 1.5 * g.cloud_slope, 0.45, 1.35), g.clouds) * sunlight * day;
    vec3 color = night + daylight;
    float dark = smoothstep(0.10, -0.12, sun);
    float seen = g.cities * dark * (1.0 - 0.85 * g.clouds) * smoothstep(0.02, 0.30, facing);
    color += param_cities * mix(param_city_color * vec3(0.95, 0.80, 0.62), vec3(0.95, 0.88, 0.76), seen) * pow(seen, 0.85) * 0.92;
    color += param_cities * param_city_color * vec3(0.90, 0.72, 0.52) * g.glow * dark * smoothstep(0.02, 0.30, facing) * (0.32 + 0.34 * g.clouds);
    float haze = pow(1.0 - facing, 3.0);
    float air = smoothstep(-0.30, 0.35, sun);
    color = mix(color, vec3(0.20, 0.36, 0.56) * air + vec3(0.024, 0.036, 0.056), haze * 0.85);
    return color + vec3(0.02, 0.05, 0.10) * air * (1.0 - facing);
}

float ink_line(float distance_to_line, float half_width) {
    return clamp(half_width - distance_to_line + 0.5, 0.0, 1.0);
}

float distance_to_multiple(float value, float period) {
    return abs(fract(value / period + 0.5) - 0.5) * period;
}

const vec3 PAPER = vec3(0.957, 0.945, 0.918), INK = vec3(0.24, 0.27, 0.31);
const vec3 LAMP = normalize(vec3(-0.55, 0.62, 0.56));

float graticule(Ground g, float pixel_degrees) {
    float latitude = g.latitude / DEGREE, longitude = g.longitude / DEGREE;
    float parallels = distance_to_multiple(latitude, 15.0) / fwidth(latitude);
    float around = min(fwidth(longitude), fwidth(fract(longitude / 360.0 + 0.25) * 360.0));
    float meridians = distance_to_multiple(longitude, 15.0) / around;
    return max(ink_line(parallels, 0.5), ink_line(meridians, 0.5) * step(abs(latitude), 75.5));
}

float hatching(Ground g, float tone) {
    const float SPACING = 0.36;
    float row = g.latitude / DEGREE / SPACING, pixels = 1.0 / fwidth(row);
    float half_width = 0.5 * tone * pixels;
    float drawn = ink_line(distance_to_multiple(row, 1.0) * pixels, half_width) * smoothstep(0.0, 0.10, tone);
    return mix(tone, drawn, smoothstep(2.5, 5.0, pixels));
}

float water_lines(float offshore, float pixel_degrees) {
    float drawn = 0.0;
    float at = 0.0;
    for (int i = 0; i < 4; i++) {
        at += 0.27 + 0.10 * float(i);
        drawn = max(drawn, ink_line(abs(offshore - at) / pixel_degrees, 0.35) * (0.62 - 0.14 * float(i)));
    }
    return drawn;
}

vec3 engraved_earth(Ground g, vec3 n, float facing, float pixel_degrees) {
    float room_for_ink = smoothstep(0.02, 0.28, facing);
    float pixel = pixel_degrees * mix(1.0, 2.2, 1.0 - facing);
    float land = smoothstep(-0.7, 0.7, g.coast / pixel);
    float shade = smoothstep(0.62, -0.55, dot(n, LAMP));
    float height = g.relief - 0.42;
    vec3 sea_wash = mix(vec3(0.875, 0.900, 0.900), vec3(0.800, 0.848, 0.862), smoothstep(-1.2, 0.0, g.coast));
    vec3 land_wash = mix(vec3(0.905, 0.900, 0.835), vec3(0.955, 0.925, 0.865), smoothstep(0.25, 0.60, g.relief));
    land_wash -= vec3(0.30, 0.33, 0.36) * clamp(-height * 1.6, 0.0, 0.5);
    vec3 color = mix(sea_wash, land_wash, land) * (1.0 - 0.10 * shade);
    color = mix(color, INK, 0.16 * graticule(g, pixel_degrees));
    color = mix(color, INK, 0.50 * room_for_ink * water_lines(-g.coast, pixel) * (1.0 - land));
    color = mix(color, param_city_color, clamp(param_cities * g.cities * land, 0.0, 1.0) * 0.50);
    color = mix(color, INK, (0.30 + 0.45 * room_for_ink) * ink_line(abs(g.coast) / pixel, 0.45));
    float overcast = 0.80 * smoothstep(0.05, 0.9, g.clouds);
    color = mix(color, vec3(0.975, 0.970, 0.955), overcast);
    return mix(color, INK, 0.34 * hatching(g, 0.62 * shade));
}

vec3 paper_with_ring(vec2 q, float from_center) {
    float unit = GLOBE_RADIUS * 0.5 * iResolution.y;
    float line_scale = iResolution.y / 1440.0;
    float degree = atan(q.x, q.y) / DEGREE;
    float around = from_center * unit * DEGREE;
    float outward = (from_center - 1.0) * unit / line_scale;
    float rings = max(ink_line(abs(outward - 26.0), 0.5), max(ink_line(abs(outward - 40.0), 0.5), 0.9 * ink_line(abs(outward - 46.0), 1.1)));
    float length_of_tick = 26.0 + (distance_to_multiple(degree, 10.0) < 0.5 ? 14.0 : distance_to_multiple(degree, 5.0) < 0.5 ? 9.0 : 5.0);
    float ticks = ink_line(distance_to_multiple(degree, 1.0) * around, 0.5) * step(26.0, outward) * step(outward, length_of_tick);
    float shadow = exp(-max(outward, 0.0) / 9.0);
    vec3 color = PAPER * (1.0 - 0.05 * shadow);
    return mix(color, INK, 0.45 * max(rings, ticks));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec2 q = (p - GLOBE_CENTER) / GLOBE_RADIUS;
    float from_center = length(q);
    vec3 dark = vec3(0.0), light = PAPER;
    vec2 slope = q * APPARENT_RADIUS;
    float k = 1.0 + dot(slope, slope);
    float under_root = 1.0 - (CAMERA_DISTANCE * CAMERA_DISTANCE - 1.0) * dot(slope, slope);
    float limb_softness = 1.5 / (GLOBE_RADIUS * 0.5 * iResolution.y);
    vec3 limb = vec3(q / from_center * sqrt(1.0 - 1.0 / (CAMERA_DISTANCE * CAMERA_DISTANCE)), 1.0 / CAMERA_DISTANCE);
    if (from_center < 1.0) {
        float distance = (CAMERA_DISTANCE - sqrt(max(under_root, 0.0))) / k;
        vec3 n = vec3(slope * distance, CAMERA_DISTANCE - distance);
        float facing = max((CAMERA_DISTANCE * n.z - 1.0) / distance, 0.0);
        float pixel_degrees = 2.0 / (iResolution.y * GLOBE_RADIUS) * (CAMERA_DISTANCE - 1.0) * APPARENT_RADIUS / DEGREE;
        Ground g = ground_at(n);
        if (iLight < 1.0) dark = night_earth(g, n, facing, pixel_degrees);
        if (iLight > 0.0) light = engraved_earth(g, n, facing, pixel_degrees);
    } else {
        if (iLight < 1.0) dark = night_sky(fragCoord, from_center - 1.0, limb);
        if (iLight > 0.0) light = paper_with_ring(q, from_center);
    }
    fragColor = vec4(mix(dark, light, iLight) + (hash(ivec2(fragCoord)) - 0.5) * 1.5 / 255.0, 1.0);
}
