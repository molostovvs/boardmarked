layout(location = 0) out vec2 place;
layout(location = 1) out float light;

const int TENTACLES = 24, ALONG = 110, CORNERS_PER_TENTACLE = 2 * ALONG + 4;
const float RIM_REACHED = 0.96;

vec3 tentacle(Animal a, Profile rim, float angle, float along, float length_, vec4 chance) {
    float way = along * length_;
    float beat = smooth_contraction(a.beats - 0.16 - way / a.stroke_length * (0.75 + 0.2 * chance.z) - 0.06 * chance.y * smoothstep(0.0, 1.0, way));
    float wave = 0.13 * exp(-0.7 * way) * mix(1.0, 0.4 + 1.0 * chance.y, smoothstep(0.0, 0.5, way)) * (0.4 - beat), rest = mix(0.60, 0.30 + 0.26 * chance.x, smoothstep(0.0, 2.6, way));
    float at_rim = 0.60 + 0.13 * (0.4 - smooth_contraction(a.beats - 0.16));
    float radius = rest + wave + (rim.radius - at_rim) * exp(-1.6 * way);
    float loose = smoothstep(0.2, 3.0, way);
    float slow = TAU * a.beats * 0.11;
    float turned = angle + loose * 0.55 * sin(1.15 * way + TAU * chance.y - slow);
    radius += loose * 0.16 * sin(1.9 * way + TAU * chance.z - 1.3 * slow);
    return in_the_wake(a, vec3(cos(turned) * radius, rim.height - way, sin(turned) * radius), way);
}

void main() {
    int which = gl_VertexIndex / CORNERS_PER_TENTACLE, corner = clamp(gl_VertexIndex % CORNERS_PER_TENTACLE - 1, 0, 2 * ALONG + 1);
    Animal a = animal(gl_InstanceIndex);
    vec4 chance = random(which + 100, int(a.seed * 100.0));
    float angle = (float(which) + 0.5 + 0.35 * (chance.w - 0.5)) / float(TENTACLES) * TAU;
    float along = float(corner >> 1) / float(ALONG);
    along *= mix(1.0, along, 0.4);
    float length_ = param_tentacles * mix(0.55, 1.15, chance.x);
    Profile rim = bell_profile(a.beats, RIM_REACHED);
    vec3 p = tentacle(a, rim, angle, along, length_, chance), next = tentacle(a, rim, angle, along + 0.004, length_, chance);
    vec2 course = normalize(next.xy - p.xy + vec2(1e-6));
    float pixel = 2.0 / iResolution.y / a.size;
    float half_width = 0.0016 + 0.0034 * exp(-1.1 * along * length_) + 0.0055 * exp(-7.0 * along * length_), drawn = max(half_width, 0.7 * pixel) + 0.9 * pixel;
    float side = (corner & 1) == 0 ? -1.0 : 1.0;
    p.xy += vec2(-course.y, course.x) * side * drawn;
    place = vec2(side * drawn / pixel, drawn / pixel);
    float near = 0.72 + 0.28 * sin(angle);
    light = half_width / max(half_width, 0.7 * pixel) * a.clearness * (1.0 - smoothstep(0.15, 1.0, along)) * near * smoothstep(0.0, 0.05, along * length_);
    gl_Position = to_screen(a, p);
}
