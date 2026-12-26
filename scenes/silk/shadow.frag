layout(location = 0) in vec2 across_and_strength;
layout(location = 0) out vec4 color;

void main() {
    float darkness = 0.17 * smoothstep(0.85, 0.15, abs(across_and_strength.x)) * across_and_strength.y;
    color = vec4(vec3(0.42, 0.36, 0.32) * darkness, darkness) + grain(gl_FragCoord.xy) / 255.0 * across_and_strength.y;
}
