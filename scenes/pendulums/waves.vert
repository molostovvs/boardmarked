layout(location = 0) out float across;
layout(location = 1) flat out float presence;

struct Order { int waves; int turns; int first; };

const int PIECES = 240;
const Order ORDERS[17] = Order[](Order(1, 0, 0), Order(2, 1, 0), Order(2, 1, 1), Order(3, 1, 0), Order(3, 1, 1), Order(3, 1, 2),
    Order(3, 2, 0), Order(3, 2, 1), Order(3, 2, 2), Order(4, 1, 0), Order(4, 1, 1), Order(4, 1, 2), Order(4, 1, 3),
    Order(4, 3, 0), Order(4, 3, 1), Order(4, 3, 2), Order(4, 3, 3));

vec3 point_of_wave(Order o, float number, float past) {
    float turns = fract(part_of_round(0.0) * float(FEWEST_SWINGS)) + float(o.first * o.turns) / float(o.waves) + number * past;
    return ball_at_phase(number, turns);
}

void main() {
    Order o = ORDERS[gl_InstanceIndex];
    float past = part_of_round(0.0) - float(o.turns) / float(o.waves);
    past -= round(past);
    presence = 1.0 - smoothstep(0.55, 1.0, abs(past) * float(o.waves * o.waves) * 5.0);
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    if (presence <= 0.0) return;
    Camera c = camera();
    float last = float(param_count - 1), number = float(gl_VertexIndex >> 1) / float(PIECES) * last;
    vec4 here = projected(point_of_wave(o, number, past), c), next = projected(point_of_wave(o, number + 0.02, past), c);
    vec2 along = (next.xy / next.w - here.xy / here.w) * vec2(aspect(), 1.0);
    vec2 normal = normalize(vec2(-along.y, along.x));
    across = (float(gl_VertexIndex & 1) * 2.0 - 1.0) * 2.0;
    vec2 at = here.xy / here.w * vec2(aspect(), 1.0) + normal * across / 720.0;
    gl_Position = vec4(at.x / aspect(), at.y, 0.0, 1.0);
}
