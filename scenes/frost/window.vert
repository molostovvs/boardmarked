layout(location = 0) flat out vec3 light_place_and_size[LIGHTS];
layout(location = 6) flat out vec3 light_color[LIGHTS];
layout(location = 12) flat out vec4 state_of_pane;

struct Light { float turns; float start; float height; float size; float strength; float cold; };

const Light LIGHT[LIGHTS] = Light[](Light(1.0, 1.57, -0.22, 0.105, 1.00, 0.0), Light(-2.0, 2.10, -0.44, 0.075, 0.50, 0.0), Light(3.0, 4.20, -0.26, 0.055, 0.42, 0.0),
    Light(-1.0, 6.30, -0.10, 0.060, 0.42, 1.0), Light(-3.0, 10.5, -0.52, 0.080, 0.50, 0.0), Light(1.0, 12.6, 0.08, 0.050, 0.38, 1.0));

vec4 pane_now() {
    const float GROWTH_CYCLES = 3.0, GROWN_AT = 0.62, THAW_AT = 0.74, THAWED = 2.6, GLEAMS = 8.0;
    float cycle = fract(GROWTH_CYCLES * iTime / LOOP_SECONDS), growth = param_cover * min(cycle / GROWN_AT, 1.0);
    float thaw = THAWED * clamp((cycle - THAW_AT) / (1.0 - THAW_AT), 0.0, 1.0);
    return vec4(growth, thaw, turns(GLEAMS), smoothstep(0.0, 0.06, cycle) - smoothstep(GROWN_AT, THAW_AT, cycle));
}

void main() {
    const float STREET_LIGHT_BY_DAY = 0.35;
    state_of_pane = pane_now();
    for (int i = 0; i < LIGHTS; i++) {
        Light l = LIGHT[i];
        float reach = i == 0 ? 0.55 : 1.12, rises = i == 0 ? 0.10 * sin(turns(2.0)) : 0.0;
        light_place_and_size[i] = vec3(aspect() * reach * sin(turns(l.turns) + l.start), l.height + rises, l.size);
        light_color[i] = l.strength * mix(param_lamp, param_ice, l.cold) * (i == 0 ? 1.0 : mix(1.0, STREET_LIGHT_BY_DAY, iLight));
    }
    gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0, 0.0, 1.0);
}
