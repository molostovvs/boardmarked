layout(location = 0) out vec2 local;
layout(location = 1) out vec3 across;
layout(location = 2) out float thread_height;
layout(location = 3) flat out int part;
layout(location = 4) flat out int number;
layout(location = 5) flat out vec3 center;
layout(location = 6) flat out vec2 path[5];

const int REFLECTION = 0, BODY = 1, THREAD = 2;
const vec2 CORNERS[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
const vec2 ROOM[2] = vec2[](vec2(1.6), vec2(1.08));

vec3 mirrored(vec3 p, int part) { return part == REFLECTION ? p * vec3(1, -1, 1) : p; }

void place_disc(vec2 corner, Camera c) {
    vec2 low = vec2(0.0), high = vec2(0.0);
    vec3 at = mirrored(center, part);
    for (int i = 0; i < 5; i++) {
        vec3 moved = (mirrored(ball(number, iTimeDelta * (1.0 - float(i) / 4.0)), part) - at) / BALL;
        path[i] = vec2(dot(moved, c.right), dot(moved, c.up));
        low = min(low, path[i]);
        high = max(high, path[i]);
    }
    vec2 spot = mix(low - ROOM[part], high + ROOM[part], corner * 0.5 + 0.5);
    gl_Position = projected(at + BALL * (spot.x * c.right + spot.y * c.up), c);
    local = spot;
}

vec2 on_screen(vec3 p, Camera c) {
    vec4 q = projected(p, c);
    return q.xy / q.w * vec2(aspect(), 1.0);
}

void place_thread(vec2 corner, Camera c) {
    const float SEEN_LENGTH = 11.0;
    vec3 top = pivot(float(number)), before = ball(number, iTimeDelta);
    float whole = distance(top, center), upper = corner.y > 0.0 ? min(SEEN_LENGTH, whole) : BALL * 0.94;
    vec2 now = on_screen(mix(center, top, upper / whole), c), then = on_screen(mix(before, top, upper / whole), c);
    vec2 along = normalize(on_screen(top * 0.4 + center * 0.6, c) - on_screen(center, c)), normal = vec2(along.y, -along.x);
    float moved = dot(then - now, normal) * 720.0, low = min(moved, 0.0), high = max(moved, 0.0);
    float side = corner.x > 0.0 ? high + 4.0 : low - 4.0;
    across = vec3(side, low - 0.5 * THREAD_WIDTH, high + 0.5 * THREAD_WIDTH);
    thread_height = upper;
    vec2 at = now + normal * side / 720.0;
    gl_Position = vec4(at.x / aspect(), at.y, 0.0, 1.0);
}

void main() {
    Camera c = camera();
    vec2 corner = CORNERS[gl_VertexIndex % 6];
    part = gl_VertexIndex / 6;
    number = number_from_far(gl_InstanceIndex);
    center = ball(number, 0.0);
    local = vec2(0.0);
    across = vec3(0.0);
    thread_height = 0.0;
    for (int i = 0; i < 5; i++) path[i] = vec2(0.0);
    if (part == THREAD) place_thread(corner, c);
    else place_disc(corner, c);
}
