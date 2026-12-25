#version 460
#extension GL_GOOGLE_include_directive : require
#include "terrain_line.glsl"
// The full-size terrain and the final picture in one pass.
layout(set = 1, binding = 0) uniform sampler2D glow;   // r: out of focus terrain, g: light around bright terrain
layout(location = 0) out vec4 o;

void main() {
    float z = 1.0 / gl_FragCoord.w;
    float g = line_coordinate(z), unit = line_unit(vec2(dFdx(g), dFdy(g)));
    float light = clamp(1.5 - abs(g - round(g)) / unit, 0.0, 1.0) * line_fade(unit) * v.x + v.y;

    vec2 uv = gl_FragCoord.xy / res, far = texture(glow, uv).rg;
    float img = mix(light, far.r, clamp((z - 35.0) / 50.0, 0.0, 1.0)) + far.g;
    vec2 d = vec2((uv.x - 0.5) * 1.3, (uv.y - 0.45) * 1.6);
    img *= clamp(1.0 - 0.55 * dot(d, d), 0.25, 1.0);
    img = (1.0 - exp(-img * 1.35)) * 0.86 + 0.012;
    // static grain: hides 8-bit banding in the dark gradients
    vec3 p = fract(vec3(gl_FragCoord.x, res.y - gl_FragCoord.y, gl_FragCoord.x) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    img += (fract((p.x + p.y) * p.z) - 0.5) * 4.0 / 255.0;
    o = vec4(img * vec3(0.985, 0.99, 1.0), 1.0);
}
