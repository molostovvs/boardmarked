layout(location = 0) in float across;
layout(location = 1) flat in float presence;
layout(location = 0) out vec4 color;

void main() {
    float line = param_traces * presence * exp(-across * across * 1.6);
    color = mix(vec4(param_color * 0.16, 0.0), vec4(param_color, 1.0) * 0.5, iLight) * min(line, 1.6);
}
