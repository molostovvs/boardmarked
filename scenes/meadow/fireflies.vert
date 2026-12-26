layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 light;

const float HALO = 0.24;

void main() {
    vec4 chance = FIREFLY_CHANCE[gl_InstanceIndex];
    vec3 place = firefly_home(gl_InstanceIndex, chance) + firefly_wander(gl_InstanceIndex);
    float to_screen = FOCAL_LENGTH / place.z;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 p = vec2(place.x, place.y - EYE_HEIGHT) * to_screen + vec2(0.0, HORIZON) + corner * HALO * max(to_screen, 0.3);
    float core = 0.0085 * to_screen * 0.5 * iResolution.y;
    light = vec4(param_glow * firefly_pulse(chance), max(core, 1.5) / (HALO * max(to_screen, 0.3) * 0.5 * iResolution.y));
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
