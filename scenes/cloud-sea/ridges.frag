#include "veil.glsl"
layout(location = 0) in vec3 place;
layout(location = 1) in float below_edge;
layout(location = 2) in vec2 rock;
layout(location = 3) in vec2 veil;
layout(location = 0) out vec4 color;

const float SOFT_SHORE = 0.075;

float climb_of_noise(vec2 from, vec2 step_) {
    vec2 middle = from + 0.5 * step_, f = fract(middle), s = f * f * (3.0 - 2.0 * f), slope = 6.0 * f * (1.0 - f);
    ivec2 cell = ivec2(floor(middle));
    vec4 n = hash_of_corners(cell);
    return dot(step_ * slope, vec2(mix(n.y - n.x, n.w - n.z, s.y), mix(n.z - n.x, n.w - n.y, s.x)));
}

float fine_climb(vec3 place) {
    vec2 q = (place.xz + vec2(0.4, 0.9) * place.y) * 102.0 / place.z, lamp = TO_LIGHT * 0.35;
    float sum = 0.0;
    for (int i = 0; i < 3; i++) {
        sum += climb_of_noise(q, lamp);
        q = mat2(1.66, 1.18, -1.18, 1.66) * q;
    }
    return sum;
}

void main() {
    vec2 screen = vec2(gl_FragCoord.x, iResolution.y - gl_FragCoord.y) / iResolution.xy;
    vec2 p = (screen * 2.0 - 1.0) * vec2(iResolution.x / iResolution.y, 1.0);
    float edge = clamp(below_edge + 0.5, 0.0, 1.0);
    vec2 in_front = place.z < FARTHEST_WITH_NARROW_STRIPS ? veil : lowest_pass_and_logarithm_of_mist_on_the_way_to_the_camera(place);
    float clear = smoothstep(0.0, SOFT_SHORE, in_front.x) * exp(-exp(in_front.y));
    if (edge * clear < 0.002) discard;

    float climb = rock.x + 1.1 * fine_climb(place);
    float lit = (1.0 - smoothstep(-2.4, 0.7, climb)) * (0.55 + 0.9 * rock.y), snow = (1.0 - smoothstep(0.3, 1.3, abs(climb))) * (1.0 - smoothstep(0.30, 0.62, rock.y)) * smoothstep(-0.1, 0.9, place.y);
    vec3 night = param_color * mix(vec3(0.016, 0.022, 0.034), vec3(0.15, 0.165, 0.19), lit) + param_color * snow * (0.045 + 0.95 * lit);
    vec3 morning = param_color * mix(0.90, 1.18, lit);
    morning = mix(morning, mix(mix(vec3(0.96), param_color, 0.55), mix(vec3(1.0), param_warmth, 0.25), lit), 0.8 * snow);
    vec3 stone = mix(mix(night, morning, iLight), sky(vec2(p.x, HORIZON)), haze(place.z) * 0.9);
    stone = mix(textureLod(iChannel2, screen, 0.0).rgb, stone, clear);
    color = vec4(stone + grain(gl_FragCoord.xy) * 1.5 / 255.0, 1.0) * edge;
}
