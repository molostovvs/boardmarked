layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 state;
layout(location = 0) out vec4 color;

const vec3 PAD_GREEN = vec3(0.078, 0.112, 0.094), PETAL = vec3(0.50, 0.45, 0.42);
const float VEINS = 15.0, HIDES_WHAT_IS_BELOW = 0.80;
const vec2 SHADOW_FALLS = vec2(0.10, -0.12);

float pad_edge(vec2 p, float key) {
    float r = length(p), angle = atan(-p.y, -p.x);
    float rim = 0.965 + 0.05 * (noise(2.2 * p / max(r, 0.001) + key) - 0.5);
    float notch = (0.5 * TAU - abs(angle) - 0.13 - 0.05 * r) * r;
    return min(rim - r, notch);
}

vec4 pad_on_water(vec2 p, float key, float pixel) {
    float r = length(p), angle = atan(-p.y, -p.x);
    float inside = pad_edge(p, key);
    float cover = smoothstep(-pixel, pixel, inside);
    float vein_angle = angle / TAU * VEINS + 0.25 * (noise(p * 3.0 + key) - 0.5);
    float vein = abs(fract(vein_angle) - 0.5) * r;
    float cloud = 0.6 * noise(p * 2.6 + key) + 0.4 * noise(p * 9.0 + key);
    vec2 uphill = vec2(cos(state.w), sin(state.w));
    vec2 to_light = vec2(-0.6 * uphill.x + 0.8 * uphill.y, 0.6 * uphill.y + 0.8 * uphill.x);
    float bowl = 0.5 + 0.5 * dot(p, to_light) / max(r, 0.05) * smoothstep(0.1, 1.0, r);
    vec3 leaf = PAD_GREEN * (0.50 + 0.55 * cloud) * (0.62 + 0.66 * bowl);
    leaf *= 1.0 + 0.40 * smoothstep(0.035, 0.0, vein) * smoothstep(0.98, 0.5, r);
    leaf += vec3(0.060, 0.074, 0.070) * smoothstep(0.045, 0.0, inside) * bowl;
    float shadow = 0.55 * smoothstep(-0.20, 0.16, pad_edge(p - turned(SHADOW_FALLS, -state.w), key));
    return vec4(leaf, 1.0) * cover + vec4(0.0, 0.0, 0.0, shadow) * (1.0 - cover);
}

vec4 pad_on_paper(vec2 p, float key, float pixel, vec3 sheet) {
    float r = length(p), angle = atan(-p.y, -p.x);
    float rough = 0.05 * (noise(p * 13.0 + key) - 0.5);
    float inside = pad_edge(p, key) + rough;
    float cover = smoothstep(-2.0 * pixel, 3.0 * pixel, inside);
    float sector = angle / TAU * VEINS + 0.3 * (noise(p * 2.0 + key) - 0.5);
    int blade = int(floor(sector)) + 40;
    float edge_width = min(2.0 * pixel * VEINS / (TAU * max(r, 0.001)), 0.5);
    float stroke = mix(hash(ivec2(blade, int(key))), hash(ivec2(blade + 1, int(key))), smoothstep(1.0 - edge_width, 1.0, fract(sector)));
    float between = smoothstep(0.01, 0.13, min(fract(sector), 1.0 - fract(sector)) * r);
    float wash = 0.6 * noise(p * 1.7 + key) + 0.4 * noise(p * 5.0 + key);
    float hair = noise(vec2(sector * 5.0, r * 2.0));
    float loaded = smoothstep(-0.9, 0.9, dot(p, vec2(cos(key), sin(key))) + 0.7 * (wash - 0.5));
    float tone = (0.05 + 0.16 * stroke + 0.22 * wash * wash + 0.06 * hair) * mix(0.35, 1.45, loaded);
    tone *= mix(1.0 - 0.6 * smoothstep(1.0, 0.3, r) * hash(ivec2(int(floor(sector + 0.5)), int(key) + 7)), 1.0, between);
    tone += 0.10 * smoothstep(0.05, 0.0, inside);
    tone *= 1.0 - 0.75 * smoothstep(0.55, 1.0, r) * smoothstep(0.45, 0.75, hair);
    tone += 0.35 * smoothstep(0.10, 0.02, r);
    float ink = clamp(tone, 0.0, 1.0);
    return vec4(sheet, 1.0) * cover * (1.0 - ink) * HIDES_WHAT_IS_BELOW + vec4(INK, 1.0) * ink * cover;
}

vec4 petal(vec2 p, float key, float pixel) {
    float along = p.x * 0.5 + 0.5;
    float half_width = 0.62 * sqrt(max(along, 0.0)) * smoothstep(1.02, 0.72, along + 0.10 * smoothstep(0.30, 0.0, abs(p.y)));
    float cover = smoothstep(-pixel, pixel, half_width - abs(p.y));
    float fold = 0.72 + 0.28 * along + 0.22 * p.y;
    vec4 night = vec4(PETAL * fold, 1.0) * 0.48;
    float wash = (0.26 + 0.30 * smoothstep(0.5, 0.0, along)) * (0.8 + 0.4 * noise(p * 3.0 + key));
    return mix(night, vec4(param_color, 1.0) * wash, iLight) * cover;
}

void main() {
    float pixel = 2.0 / (iResolution.y * state.y), key = 5.0 * state.z;
    if (state.x < 0.5) color = petal(place, key, pixel);
    else color = mix(pad_on_water(place, key, pixel), pad_on_paper(place, key, pixel, paper(vec2(gl_FragCoord.x, iResolution.y - gl_FragCoord.y) * 1440.0 / iResolution.y)), iLight);
}
