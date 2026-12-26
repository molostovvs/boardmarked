const float TAU = 6.2831853, LOOP_SECONDS = 450.0;
const float TURNS_AROUND_RING = 2.0, TURNS_THROUGH_HOLE = 3.0;
const float WINDING = 0.48, TUBE = 0.25;
const float CAMERA_DISTANCE = 4.2, ZOOM = 2.3;
const int PLACES_THAT_CAN_HIDE = 110;
const vec3 LAMP = normalize(vec3(-0.5, 0.65, 0.6));

float whole_turns(float count) {
    return count * iTime / LOOP_SECONDS * TAU;
}

vec3 out_of_ring(float s) {
    float around = TURNS_AROUND_RING * s, through = TURNS_THROUGH_HOLE * s;
    return vec3(cos(through) * vec2(cos(around), sin(around)), sin(through));
}

vec3 knot(float s) {
    float around = TURNS_AROUND_RING * s;
    return vec3(cos(around), sin(around), 0.0) + WINDING * out_of_ring(s);
}

vec3 rotate(vec3 p, vec3 axis, float angle) {
    float c = cos(angle);
    return p * c + cross(axis, p) * sin(angle) + axis * dot(axis, p) * (1.0 - c);
}

vec3 seen_by_camera(vec3 p) {
    p = rotate(p, vec3(0.0, 0.0, 1.0), whole_turns(2.0));
    return rotate(p, normalize(vec3(1.0, 0.25, 0.0)), 0.9 + 0.55 * sin(whole_turns(3.0)));
}

vec3 normal_of_tube(float s, float around_tube) {
    vec3 along = normalize(knot(s + 0.001) - knot(s - 0.001)), outward = out_of_ring(s);
    return outward * cos(around_tube) + cross(along, outward) * sin(around_tube);
}

vec2 to_pixel(vec3 p) {
    return vec2(0.55, 0.5) * iResolution.xy + p.xy / (CAMERA_DISTANCE - p.z) * ZOOM * 0.5 * iResolution.y;
}

float light_on(vec3 p, vec3 normal) {
    vec3 to_camera = normalize(vec3(0.0, 0.0, CAMERA_DISTANCE) - p);
    float front = smoothstep(-0.25, 0.7, dot(normal, to_camera)), lamp = 0.5 + 0.5 * dot(normal, LAMP);
    float nearer_is_brighter = exp(0.7 * (p.z - 0.35));
    return mix(0.06, 0.2 + 1.1 * lamp * lamp, front) * nearer_is_brighter;
}

float shade_on(vec3 normal) {
    float lamp = 0.5 + 0.5 * dot(normal, LAMP);
    return 1.0 - lamp * lamp;
}

float facing_camera(vec3 p, vec3 normal) {
    return dot(normal, normalize(vec3(0.0, 0.0, CAMERA_DISTANCE) - p));
}

struct Cover { float hidden, shadow; };

Cover cover_by_other_parts(vec3 p) {
    vec3 to_camera = normalize(vec3(0.0, 0.0, CAMERA_DISTANCE) - p);
    Cover cover = Cover(0.0, 0.0);
    for (int i = 0; i < PLACES_THAT_CAN_HIDE; i++) {
        vec3 there = seen_by_camera(knot(TAU * float(i) / float(PLACES_THAT_CAN_HIDE))) - p;
        float nearer = dot(there, to_camera), beside = length(there - nearer * to_camera), other_part = smoothstep(0.30, 0.45, nearer);
        cover.hidden = max(cover.hidden, smoothstep(TUBE * 1.16, TUBE * 1.02, beside) * other_part);
        cover.shadow = max(cover.shadow, smoothstep(TUBE * 2.3, TUBE, beside) * other_part);
    }
    return cover;
}
