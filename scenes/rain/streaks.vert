layout(location = 0) out float across;
layout(location = 1) out vec4 light;

const float STREAKS_PER_DROP = 5.0;
const int ROWS = 5;
const float SLANT = 0.075, HALF_WIDTH_PIXELS = 0.8;

void main() {
    vec4 slot = random(uvec2(gl_InstanceIndex, 4211));
    float nearness = slot.x * slot.x * slot.x;
    float falls = floor(LOOP_SECONDS / mix(1.7, 0.75, nearness));
    float progress = iTime / LOOP_SECONDS * falls + slot.y;
    float age = fract(progress) * LOOP_SECONDS / falls;
    vec4 chance = random(uvec2(gl_InstanceIndex + 31337, int(progress) % int(falls)));

    float aspect = iResolution.x / iResolution.y;
    float end = mix(HORIZON - 0.06, -1.40, clamp(nearness * 1.6 + 0.5 * chance.y * step(0.10, nearness), 0.0, 1.0));
    float height = mix(0.05, 0.30, nearness) * (0.7 + 0.6 * chance.w);
    float sharp_height = height;
    height += (1.05 - end) * falls / LOOP_SECONDS * exposure_beyond_normal();
    float up = float(gl_VertexIndex >> 1) / float(ROWS - 1);
    vec2 p = vec2((chance.x * 2.0 - 1.0) * (aspect + 0.15), mix(1.05, end, fract(progress)) + up * height);
    float falling = step(chance.z, gust(iTime - age, p.x)) * (1.0 - smoothstep(0.94, 1.0, fract(progress)));
    if (falling == 0.0 || float(gl_InstanceIndex) >= float(param_drops) * STREAKS_PER_DROP) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    p.x += SLANT * (p.y - HORIZON);

    across = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float wanted_half_width = HALF_WIDTH_PIXELS * iResolution.y / 1440.0 * (0.8 + 1.1 * nearness);
    float half_width = max(wanted_half_width, 0.75);

    float lit = 0.0;
    for (int i = 0; i < LAMPS; i++) {
        vec2 d = p - LAMP[i].place - vec2(0.0, HORIZON);
        lit += LAMP[i].light / (1.0 + 70.0 * dot(d, d));
    }
    float body = sin(up * 0.5 * TAU) * falling * wanted_half_width / half_width * sharp_height / height;
    vec3 night = (param_color * 0.055 + param_lamps * 0.20 * lit) * param_brightness;
    float ink = mix(0.16, 0.30, nearness);
    light = mix(vec4(night, 0.0), vec4(param_color * ink, ink), iLight) * body;
    vec2 place = p + vec2(across * half_width * 2.0 / iResolution.y, 0.0);
    gl_Position = vec4(place.x / aspect, place.y, 0.0, 1.0);
}
