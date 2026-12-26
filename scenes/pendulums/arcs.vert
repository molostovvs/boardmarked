layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 ball_now;

void main() {
    int number = number_from_far(gl_InstanceIndex);
    float turns = turns_of(number, 0.0);
    float along = float(gl_VertexIndex >> 1) / 40.0 * 2.0 - 1.0, side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    Camera c = camera();
    float half_turn = 0.5 * float(gl_VertexIndex >> 1) / 40.0;
    vec4 here = projected(ball_at_phase(float(number), half_turn), c), next = projected(ball_at_phase(float(number), half_turn + 0.002), c);
    vec2 screen = here.xy / here.w * vec2(aspect(), 1.0), direction = (next.xy / next.w - here.xy / here.w) * vec2(aspect(), 1.0);
    vec2 normal = normalize(vec2(-direction.y, direction.x));
    float half_width = mix(0.45 * BALL * FOCAL_LENGTH / here.w, 2.0 / 720.0, iLight);
    place = vec2(half_turn, side * half_width * 720.0);
    ball_now = vec4(turns, seconds_of_swing(float(number)), half_width * 720.0, 0.0);
    vec2 at = screen + normal * side * half_width;
    gl_Position = vec4(at.x / aspect(), at.y, 0.0, 1.0);
}
