#include "distance.glsl"
layout(location = 0) in float above_field;
layout(location = 0) out vec4 color;

void main() {
    vec2 pixel = vec2(gl_FragCoord.x, iResolution.y - gl_FragCoord.y), p = (2.0 * pixel - iResolution.xy) / iResolution.y;
    float alpha = smoothstep(1.0, -1.0, above_field);
    color = vec4((field(p) + grain(pixel) * 1.5 / 255.0) * alpha, alpha);
}
