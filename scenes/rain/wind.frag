const int WAVES = 9;
const float SLOPE = 0.013;

void mainImage(out vec4 slope, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float below = HORIZON - p.y;
    slope = vec4(0.0);
    if (below < 0.004) return;
    float z = FOCAL_LENGTH / below;
    vec2 water = vec2(p.x * z / FOCAL_LENGTH, z);
    float pixel_depth = 2.0 / iResolution.y * z * z / FOCAL_LENGTH, pixel_width = 2.0 / iResolution.y * z / FOCAL_LENGTH;
    float t = loop_angle();
    float calm = 0.55 + 0.9 * smooth_noise(water * vec2(0.35, 0.22) + vec2(12.0, 5.0));
    water += 0.10 * vec2(sin(2.1 * water.y + 140.0 * t), sin(1.7 * water.x - 170.0 * t));
    float frequency = 5.5;
    vec2 sum = vec2(0.0);
    for (int i = 0; i < WAVES; i++) {
        float angle = 1.45 + 1.5 * sin(float(i) * 2.4 + 0.6);
        vec2 direction = vec2(cos(angle), sin(angle));
        float rounds = round(sqrt(frequency) * 95.0);
        vec2 footprint = direction * frequency * vec2(pixel_width, pixel_depth);
        float visible = exp(-3.0 * dot(footprint, footprint));
        sum += direction * visible * cos(dot(water, direction) * frequency + rounds * t + float(i) * 1.9);
        frequency *= 1.42;
    }
    slope.xy = sum * SLOPE * calm;
}
