layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 tint;

const float RADIUS = 1.55 / 720.0, SPRITE = 1.9, EXPOSURE = 1.0 / 45.0;
const float ULTRAWIDE = 3440.0 / 1440.0;

void main() {
    ivec2 grains = textureSize(iChannel0, 0);
    int as_dense_as_on_an_ultrawide_screen = int(float(param_count) * min(aspect() / ULTRAWIDE, 1.0));
    if (gl_InstanceIndex >= min(grains.x * grains.y, as_dense_as_on_an_ultrawide_screen)) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec4 state = texelFetch(iChannel0, ivec2(gl_InstanceIndex % grains.x, gl_InstanceIndex / grains.x), 0);
    vec4 r = random(uvec2(gl_InstanceIndex, 5u));
    float radius = RADIUS * param_grain * (0.70 + 0.65 * r.x * r.x + 0.15 * r.y);

    float speed = length(state.zw), trail = speed * EXPOSURE;
    vec2 along = trail > 0.3 * radius ? state.zw / speed : vec2(1.0, 0.0), aside = vec2(-along.y, along.x);
    corner = (vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0) * SPRITE;
    vec2 at = state.xy + corner.x * (radius + 0.5 * trail) * along + corner.y * radius * aside;

    float facet = 0.62 + 0.38 * r.z, glint = r.w > 0.965 ? 1.0 : 0.0;
    float lamp = lamp_light(state.xy);
    vec3 at_night = param_sand * facet * (0.62 + 0.62 * lamp) + glint * 0.55 * lamp;
    vec3 color = mix(at_night, param_sand * (0.75 + 0.5 * r.z) + glint * 0.22, iLight);
    tint = vec4(color, radius / (radius + 0.35 * trail));
    gl_Position = vec4(at.x / aspect(), at.y, 0.0, 1.0);
}
