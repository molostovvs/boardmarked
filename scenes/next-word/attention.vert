layout(location = 0) out vec4 ink;
layout(location = 1) out vec2 across;

const int THREADS_OF_A_TOKEN = 180;
const float PIECES = 48.0;

float arrival(float order) { return 0.05 * order; }

vec2 arc(float turn, float width, float rise) {
    return vec2(-0.5 * width * (1.0 + cos(PI * turn)), rise * sin(PI * turn));
}

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    int tokens_ago = gl_InstanceIndex / THREADS_OF_A_TOKEN;
    vec3 thread = texelFetch(iChannel0, ivec2(gl_InstanceIndex % THREADS_OF_A_TOKEN, earlier_token(tokens_ago)), 0).xyz * 255.0;
    float distance_back = thread.x, order = thread.y, spread = thread.z / 255.0 - 0.5;
    float age = float(tokens_ago) + part_of_token();
    float reached = smoothstep(arrival(order), arrival(order) + 0.30, age);
    if (reached <= 0.0) return;

    float width = distance_back * column_width();
    float rise = 3.35 * unit_of_height() * (1.0 - exp(-distance_back / 4.5)) * (1.0 + 0.05 * spread);
    float side_of_line = int(order + 0.5) % 2 == 0 ? 1.0 : -1.0;
    float turn = float(gl_VertexIndex >> 1) / PIECES;
    vec2 here = arc(turn, width, rise), next = arc(turn + 0.004, width, rise);
    vec2 direction = normalize(next - here);
    vec2 foot = now() - vec2(part_of_token() + float(tokens_ago), 0.0) * column_width();
    foot += vec2(spread * 0.18 * em(), 0.52 * em());
    vec2 pixel = foot + here;

    float front = smoothstep(0.0, 0.12, reached * 1.12 - turn);
    float freshness = exp(-1.1 * max(age - 0.75, 0.0));
    float feet = smoothstep(0.0, 0.05, turn) * smoothstep(1.0, 0.95, turn);
    float last_seen = smoothstep(16.0, 13.0, age);
    float strength = param_threads * mix(0.055, 0.30, freshness) * front * feet * last_seen;
    vec3 night = mix(param_past * 0.8, param_color, 0.75 * freshness);
    vec3 day = mix(param_past, param_color, 0.6 * freshness);
    ink = vec4(mix(night, day, iLight), min(strength * mix(1.0, 1.2, iLight), 1.0));

    float half_width = 0.55 * line_width();
    float side = float(gl_VertexIndex & 1) * 2.0 - 1.0, reach = half_width + 0.7;
    across = vec2(side * reach, half_width);
    pixel += vec2(-direction.y, direction.x) * side * reach;
    pixel.y = now().y + side_of_line * (pixel.y - now().y);
    gl_Position = on_screen(pixel);
}
