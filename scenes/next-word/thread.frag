layout(location = 0) in vec4 ink;
layout(location = 1) in vec2 across;
layout(location = 0) out vec4 color;

float grain() {
    return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)) + across.x)) - 0.5;
}

void main() {
    float line = smoothstep(across.y + 0.6, across.y - 0.6, abs(across.x));
    float alpha = ink.a * line;
    color = vec4(ink.rgb * alpha, alpha) + grain() / 255.0 * line;
}
