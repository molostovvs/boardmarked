layout(location = 0) in vec2 corner;
layout(location = 1) flat in vec4 shape;
layout(location = 2) flat in vec4 look;
layout(location = 3) flat in mat3 tumbled;
layout(location = 0) out vec4 color;

const vec3 SUN_IN_VIEW = vec3(dot(TO_SUN.xy, RIGHTWARD), TO_SUN.z, -dot(TO_SUN.xy, FORWARD));

const int FACETS = 15;
const float GOLDEN_ANGLE = 2.3999632;

vec3 cut_into_facets(vec3 normal) {
    vec3 own = normal * tumbled, facet = own;
    float nearest = -1.0, second = -1.0;
    for (int i = 0; i < FACETS; i++) {
        float n = float(i), z = 1.0 - (2.0 * n + 1.0) / float(FACETS), a = n * GOLDEN_ANGLE + shape.y * 3.0 * z;
        vec3 way = vec3(sqrt(1.0 - z * z) * vec2(cos(a), sin(a)), z);
        float near = dot(own, way) + 0.10 * sin(n * 5.0 + TAU * shape.z);
        if (near > nearest) { second = nearest; nearest = near; facet = way; } else second = max(second, near);
    }
    vec3 rough = 0.07 * sin(own.yzx * 9.0 + 5.0 * own.zxy + TAU * shape.xyz) + 0.07 * sin(own.zxy * 23.0 + 17.0 * own.yzx);
    return tumbled * normalize(mix(own, facet, 0.45 + 0.40 * smoothstep(0.0, 0.06, nearest - second)) + rough);
}

float relief_of_moon(vec2 p) { vec2 q = vec2(0.8 * p.x + 0.6 * p.y, 0.8 * p.y - 0.6 * p.x);
    return 0.7 * noise(p * 2.1 + 20.0, 64) + 0.45 * noise(q * 4.7 + 40.0, 64) + 0.2 * noise(p * 11.0 + 30.0, 64); }

void main() {
    float pixels = shape.w, moon = look.w, d;
    vec3 normal;
    if (moon > 0.5) {
        vec2 p = vec2(corner.x, corner.y * 1.30);
        d = length(p) - 0.05 * smoothstep(0.16, 0.0, abs(corner.y)) * smoothstep(0.5, 1.0, abs(corner.x));
        vec2 slope = vec2(relief_of_moon(p + vec2(0.10, 0.0)), relief_of_moon(p + vec2(0.0, 0.10))) - relief_of_moon(p);
        normal = normalize(vec3(p, sqrt(max(1.0 - d * d, 0.0))) - vec3(slope * 0.9, 0.0));
    } else {
        float turn = TAU * shape.x;
        vec2 p = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * corner;
        p.y *= 1.0 + 0.45 * shape.y;
        d = length(p + 0.13 * sin(p.yx * 3.1 + TAU * shape.yz) + 0.045 * sin(p.yx * 7.3 + TAU * shape.zx));
        normal = vec3(corner / max(length(corner), 0.001) * min(d, 1.0), sqrt(max(1.0 - d * d, 0.0)));
        if (pixels > 4.0) normal = cut_into_facets(normalize(normal));
    }
    float cover = clamp((1.0 - d) * pixels + 0.5, 0.0, 1.0) * look.x;
    if (cover <= 0.0) discard;

    float lit = max(dot(normal, SUN_IN_VIEW), 0.0) * look.y;
    float shine = (0.045 + 0.80 * lit) * mix(0.65, 1.1, max(look.z, moon));
    vec4 dark = vec4(param_color * shine * param_brightness, 1.0) * cover;

    float outline = clamp(1.3 - abs(1.0 - d) * pixels * 0.8, 0.0, 1.0);
    float hatch = hatched(gl_FragCoord.xy, 5.0 * iResolution.y / 1440.0, 0.50 * smoothstep(0.45, 0.05, lit));
    vec4 light = vec4(mix(PAPER, param_color, 0.68 * max(outline, hatch)), 1.0) * cover;
    color = mix(dark, light, iLight);
}
