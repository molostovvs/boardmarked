layout(location = 0) in vec4 color;
layout(location = 1) in vec2 above;
layout(location = 0) out vec4 fragColor;

void main() {
    float trees = clamp(0.5 - above.x, 0.0, 1.0), alpha = color.a * trees * trees * (3.0 - 2.0 * trees);
    fragColor = vec4((in_mist(color.rgb, above.y) + grain(gl_FragCoord.xy) * 1.5 / 255.0) * alpha, alpha);
}
