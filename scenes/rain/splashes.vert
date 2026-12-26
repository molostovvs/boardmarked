layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 light;

const int DROPLETS = 6;
const float GRAVITY = 0.55, FARTHEST = 7.0, JET_DELAY = 0.12;
const vec2 CORNERS[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));

void main() {
    Drop d = drop_at(gl_InstanceIndex);
    corner = CORNERS[gl_VertexIndex % 6];
    int droplet = gl_VertexIndex / 6;
    bool jet = droplet == 0;
    vec4 chance = random(uvec2(gl_InstanceIndex * 8 + droplet, int(d.chance.y * 65536.0)));
    float speed_up = jet ? 0.17 : 0.07 + 0.08 * chance.x, speed_out = jet ? 0.0 : 0.03 + 0.05 * chance.y;
    float angle = (float(droplet) + chance.z) * TAU / float(DROPLETS - 1);
    float age = d.age - (jet ? JET_DELAY : 0.0);
    float height = speed_up * age - 0.5 * GRAVITY * age * age;
    vec4 clip = to_clip(d, vec3(cos(angle) * speed_out * age, height, sin(angle) * speed_out * age));
    float size = (jet ? 5.0 : 3.4) * d.strength * 1.4 / d.distance;
    float radius = max(size * iResolution.y / 1440.0, 1.0);
    clip.xy += corner * vec2(1.0, jet ? 1.8 : 1.2) * radius * 2.0 / iResolution.xy * clip.w;
    bool flies = d.strength > 0.0 && age > 0.0 && height > 0.0 && d.distance < FARTHEST;
    float visible = min(1.0, 2.4 / d.distance) * smoothstep(0.0, 0.12, age) * (1.0 - smoothstep(0.02, 0.15, exposure_beyond_normal()));
    light = mix(vec4(param_color * 0.26 * param_brightness, 0.0), vec4(param_color, 1.0) * 0.28, iLight) * visible;
    gl_Position = flies ? clip : vec4(0.0, 0.0, 0.0, 1.0);
}
