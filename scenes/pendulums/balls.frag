layout(location = 0) in vec2 local;
layout(location = 1) in vec3 across;
layout(location = 2) in float thread_height;
layout(location = 3) flat in int part;
layout(location = 4) flat in int number;
layout(location = 5) flat in vec3 center;
layout(location = 6) flat in vec2 path[5];
layout(location = 0) out vec4 color;

const int REFLECTION = 0, THREAD = 2;
const float EXPOSURE = 2.3;

struct Seen { float share; vec2 from_center; };

Seen seen_during_frame(float edge) {
    float share = 0.0;
    vec2 centers = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 step = path[i + 1] - path[i], q = local - path[i];
        float moved = max(length(step), 1e-5), along = dot(q, step) / moved;
        float beside = sqrt(max(dot(q, q) - along * along, 0.0)), chord = sqrt(max(1.0 - beside * beside, 0.0));
        vec2 span = clamp((along + vec2(-chord, chord)) / moved, 0.0, 1.0);
        float swept = (span.y - span.x) * clamp((1.0 - beside) / edge + 0.5, 0.0, 1.0);
        float still = smoothstep(1.0 + 0.5 * edge, 1.0 - 0.5 * edge, length(q - 0.5 * step));
        float moving = smoothstep(1.0, 3.0, moved / edge);
        float part_share = mix(still, swept, moving);
        share += 0.25 * part_share;
        centers += part_share * (path[i] + step * mix(0.5, 0.5 * (span.x + span.y), moving));
    }
    return Seen(share, local - centers / max(4.0 * share, 1e-4));
}

vec3 lamp_seen(vec3 from, vec3 dir, float blur) {
    vec3 facing = normalize(vec3(0.0, 0.5, 0.0) - LAMP), side = normalize(cross(vec3(0, 1, 0), facing)), up = cross(facing, side);
    float toward = dot(LAMP - from, facing) / dot(dir, facing);
    if (toward < 0.0) return vec3(0.0);
    vec3 hit = from + dir * toward - LAMP;
    vec2 at = vec2(dot(hit, side), dot(hit, up)) / LAMP_HALF_SIZE;
    vec2 inside = smoothstep(1.0 + blur, 1.0 - blur, abs(at));
    return vec3(3.0 * inside.x * inside.y * (0.70 - 0.30 * at.y));
}

float open_to(vec3 from, vec3 dir) {
    float open = 1.0;
    for (int i = -1; i <= 1; i += 2) {
        int other = number + i;
        if (other < 0 || other >= param_count) continue;
        vec3 to = ball(other, 0.0) - from;
        float along = dot(to, dir);
        if (along > 0.0) open *= smoothstep(0.85, 1.05, sqrt(max(dot(to, to) - along * along, 0.0)) / BALL);
    }
    return open;
}

vec3 room_seen(vec3 from, vec3 dir, float blur) {
    vec3 light;
    if (dir.y < -0.01) {
        vec2 hit = from.xz - dir.xz * from.y / dir.y;
        float under = smoothstep(0.1, 1.3, length(hit - center.xz) / BALL * 0.6);
        light = light_on_floor(hit) * 5.0 * under;
    } else {
        light = vec3(0.004) + 0.09 * exp(-dir.y * 5.0) * smoothstep(0.1, 1.0, dir.x);
    }
    return (light + lamp_seen(from, dir, blur)) * mix(0.4, 1.0, open_to(from, dir));
}

vec3 metal(vec3 normal, vec3 looking, float blur) {
    float grazing = pow(1.0 - max(dot(normal, -looking), 0.0), 5.0);
    vec3 tint = mix(pow(param_color, vec3(2.2)), vec3(1.0), grazing);
    vec3 toward_lamp = normalize(LAMP - center);
    float sheen = 0.06 * max(dot(normal, toward_lamp), 0.0);
    return tint * EXPOSURE * (room_seen(center + normal * BALL, reflect(looking, normal), blur) + sheen);
}

float engraved(vec3 normal, float from_center, float pixel) {
    float moved = length(path[4] - path[0]);
    float lit = dot(normal, normalize(LAMP - center)), radius_pixels = 1.0 / pixel;
    float rings = max(round(radius_pixels * iResolution.y / 1440.0 / 2.7), 7.0);
    float place = acos(clamp(lit, -1.0, 1.0)) / PI * rings;
    float slope = max(length(vec2(dFdx(place), dFdy(place))), 1e-3);
    float width = smoothstep(0.85, -0.55, lit) * 0.52;
    float line = clamp((0.5 * width - abs(fract(place) - 0.5)) / slope + 0.5, 0.0, 1.0) * smoothstep(0.05, 0.25, width);
    float outline = smoothstep(2.4, 1.0, abs(1.0 - from_center) / pixel);
    return mix(max(line, outline), 0.8 * width, smoothstep(0.25, 1.1, moved));
}

vec4 thread_color() {
    float half_pixel = 720.0 / iResolution.y;
    float covered = max(min(across.z, across.x + half_pixel) - max(across.y, across.x - half_pixel), 0.0) / (2.0 * half_pixel);
    covered *= THREAD_WIDTH / (across.z - across.y);
    float lit = 0.42 * exp(-thread_height * 0.26) + 0.03;
    return mix(vec4(param_color * lit, 0.6), vec4(param_color, 1.0) * 0.62, iLight) * covered;
}

void main() {
    if (part == THREAD) {
        color = thread_color();
        return;
    }
    Camera c = camera();
    float pixel = fwidth(local.x), edge = part == REFLECTION ? 0.7 : pixel;
    Seen seen = seen_during_frame(edge);
    if (seen.share <= 0.0) discard;
    float from_center = min(length(seen.from_center), 0.999);
    vec2 flat_normal = seen.from_center * from_center / max(length(seen.from_center), 1e-4);
    vec3 normal = flat_normal.x * c.right + flat_normal.y * c.up - sqrt(1.0 - from_center * from_center) * c.forward;
    vec3 at = part == REFLECTION ? center * vec3(1, -1, 1) : center;
    vec3 looking = normalize(at - c.place);
    if (part == REFLECTION) {
        normal.y = -normal.y;
        looking.y = -looking.y;
        float depth = clamp(1.0 - 0.45 * (center.y - REST_HEIGHT) - 0.25 * (1.0 - local.y), 0.0, 1.0);
        float strength = 0.17 * depth * (1.0 - iLight);
        color = vec4(encoded(metal(normal, looking, 0.9)), 1.0) * strength * seen.share;
        return;
    }
    vec3 drawn = mix(PAPER + 0.015, param_color, engraved(normal, length(seen.from_center), pixel));
    color = vec4(mix(encoded(metal(normal, looking, 0.12)), drawn, iLight), 1.0) * seen.share;
}
