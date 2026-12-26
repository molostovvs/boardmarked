const int STEPS = 28;
const vec2 TOWN = vec2(-0.9, 6.2);

vec3 cloud(vec4 surface, vec2 place) {
    float light = surface.y, open = smoothstep(-0.09, 0.07, surface.z);
    vec3 night = param_color * mix(vec3(0.030, 0.040, 0.060), vec3(0.085, 0.105, 0.135), open) + param_color * light * mix(0.12, 0.74, open * open);
    vec2 to_town = (place - TOWN) / vec2(0.9, 1.1);
    night += param_warmth * 0.45 * exp(-dot(to_town, to_town)) * (1.0 - 0.7 * open);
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
    float step_height = (HIGHEST - LOWEST) / float(STEPS);
    for (int i = 1; i <= STEPS; i++) {
        float y = HIGHEST - step_height * float(i), z = (CAMERA_HEIGHT - y) / down;
        float inside = texture(iChannel0, map_of_ground(ray * z)).x - y;
        if (inside > 0.0) {
            float entered = previous_inside < 0.0 ? inside / (inside - previous_inside) : 1.0;
            vec2 place = ray * mix(z, previous_z, entered);
            float density = min(0.5 * (max(previous_inside, 0.0) + inside) / SOFTNESS, 1.0);
            float stays = exp(-DENSITY * density * entered * (z - previous_z));
            float weight = left * (1.0 - stays);
            sum += weight * mix(cloud(texture(iChannel0, map_of_ground(place)), place), far_color, haze(z));
            left *= stays;
            if (left < 0.01) break;
        }
        previous_inside = inside;
        previous_z = z;
    }
    fragColor = vec4(sum + left * far_color, 1.0);
}
