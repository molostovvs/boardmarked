#include "tree.glsl"

layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 light;

const int BRANCHES = 2, GRAINS = 60;
const float FALLS_PER_LOOP = 60.0, LASTS_SECONDS = 6.5;

void main() {
    int branch = gl_InstanceIndex / GRAINS;
    float progress = iTime / LOOP_SECONDS * FALLS_PER_LOOP + float(branch) / float(BRANCHES);
    float seconds = fract(progress) * LOOP_SECONDS / FALLS_PER_LOOP;
    vec4 which = random(uvec2(int(progress) % int(FALLS_PER_LOOP), 500 + branch));
    vec4 chance = random(uvec2(gl_InstanceIndex, 600 + int(progress) % int(FALLS_PER_LOOP))), more = random(uvec2(gl_InstanceIndex, 601));
    float side = which.x < 0.55 ? -1.0 : 1.0, z = mix(18.0, 24.0, which.y);
    vec3 start = vec3(side * (aspect() - mix(0.15, 1.05, which.z)) * z / FOCAL_LENGTH, mix(4.5, 9.5, which.w), z);
    float late = 0.9 * chance.x, age = max(seconds - late, 0.0), clump = step(0.86, chance.w);
    float slows = mix(0.55, 1.5, clump), fallen = slows * (age - 0.55 * (1.0 - exp(-age / 0.55)));
    vec3 place = start + vec3((chance.y - 0.5) * 1.7, 0.10 * (chance.z - 0.5) - fallen, 0.0);
    place.x += (more.x - 0.5) * 0.55 * sqrt(age) + 0.35 * (drift_of_air(iTime) - drift_of_air(iTime - age));
    float size = mix(0.10 + 0.30 * more.y + 0.16 * age, 0.06, clump);
    float visible = step(0.001, age) * smoothstep(0.0, 0.25, age) * exp(-age * mix(0.62, 0.9, clump)) * smoothstep(LASTS_SECONDS, LASTS_SECONDS - 1.5, seconds);

    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 p = to_screen(place) + corner * size * vec2(1.0, 1.25) * FOCAL_LENGTH / z;
    float alpha = visible * mix(0.26, 0.6, clump);
    light = vec4(mix(param_color * 0.62, vec3(0.985), iLight), 1.0) * alpha;
    gl_Position = visible > 0.0 ? vec4(p.x / aspect(), p.y, 0.0, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}
