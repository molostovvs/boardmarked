const float PIXELS_OF_AN_EDGE = 3.0;
const int STEPS = 48;
const float STEEPEST_CLOUD = 0.8;
const vec2 TOWN = vec2(-0.9, 6.2);

vec3 cloud(vec4 surface, vec2 place) {
    float light = surface.y, open = smoothstep(-0.09, 0.07, surface.z);
    vec3 night = param_color * mix(vec3(0.036, 0.049, 0.074), vec3(0.105, 0.130, 0.165), open) + param_color * light * mix(0.12, 0.90, open * open);
    float from_town = length((place - TOWN) / vec2(1.0, 1.3));
    night += param_warmth * (0.14 * exp(-1.8 * from_town) + 0.34 * exp(-5.0 * from_town * from_town)) * (1.0 - 0.6 * open);
    vec3 morning = mix(mix(vec3(0.96), param_color, mix(0.62, 0.35, open)), mix(vec3(1.0, 0.985, 0.965), param_warmth, 0.12), light);
    return mix(night, morning, iLight);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float down = (HORIZON - p.y) / FOCAL_LENGTH;
    vec3 far_color = sky(vec2(p.x, HORIZON));
    if (down < 0.001) {
        fragColor = vec4(far_color, 1.0);
        return;
    }
    vec2 ray = vec2(p.x / FOCAL_LENGTH, 1.0);
    float left = 1.0, previous_z = (CAMERA_HEIGHT - HIGHEST) / down, previous_inside = 0.0;
    vec3 sum = vec3(0.0);
    float step_height = (HIGHEST - LOWEST) / float(STEPS), fastest_approach = step_height * (1.0 + STEEPEST_CLOUD / down);
    int next;
    for (int i = 1; i <= STEPS; i = next) {
        next = i + 1;
        float y = HIGHEST - step_height * float(i), z = (CAMERA_HEIGHT - y) / down;
        float inside = texture(iChannel0, map_of_ground(ray * z)).x - y;
        if (inside > 0.0) {
            float entered = 1.0;
            if (previous_inside < 0.0) {
                entered = inside / (inside - previous_inside);
                float between = texture(iChannel0, map_of_ground(ray * mix(z, previous_z, entered))).x - (y + step_height * entered);
                entered = between > 0.0 ? mix(entered, 1.0, between / (between - previous_inside)) : entered * inside / (inside - between);
            }
            vec2 place = ray * mix(z, previous_z, entered);
            float density = min(0.5 * (max(previous_inside, 0.0) + inside) / SOFTNESS, 1.0);
            float edge = PIXELS_OF_AN_EDGE * 2.0 / iResolution.y * z / FOCAL_LENGTH;
            float stays = max(exp(-DENSITY * density * entered * (z - previous_z)), 1.0 - inside / edge);
            float weight = left * (1.0 - stays);
            sum += weight * mix(cloud(texture(iChannel0, map_of_ground(place)), place), far_color, haze(z));
            left *= stays;
            if (left < 0.01) break;
        } else next = i + max(int(-inside / fastest_approach), 1);
        previous_inside = inside;
        previous_z = z;
    }
    fragColor = vec4(sum + left * far_color, 1.0);
}
