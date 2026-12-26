layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 ball_now;
layout(location = 0) out vec4 color;

const float MEMORY_SECONDS = 0.55;

float seconds_since(float turns) { return fract(ball_now.x - turns) * ball_now.y; }

void main() {
    float since = min(seconds_since(place.x), seconds_since(-place.x));
    float body = place.y / ball_now.z;
    float at_the_ends = smoothstep(0.0, 0.10, min(place.x, 0.5 - place.x));
    float trail = exp(-since / MEMORY_SECONDS) * pow(max(1.0 - body * body, 0.0), 3.0) * at_the_ends;
    float dots = smoothstep(0.35, 0.5, abs(fract(place.x * 60.0) - 0.5) * 2.0);
    float line = exp(-place.y * place.y * 1.6) * dots;
    color = mix(vec4(param_color * 0.10 * trail, 0.0), vec4(param_color, 1.0) * 0.35 * line, iLight) * min(param_traces, 2.0);
}
