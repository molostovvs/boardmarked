#version 460
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
// Replaces the terrain in the output image by the final picture.
layout(input_attachment_index = 0, set = 1, binding = 3) uniform subpassInput scene;
layout(set = 1, binding = 0) uniform sampler2D glowTex;
layout(push_constant) uniform Size { vec2 res; };
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;

void main() {
    vec4 s = subpassLoad(scene);
    vec2 glow = texture(glowTex, uv).rg;
    float img = mix(decode_light(s), glow.r, s.g) + glow.g;
    vec2 d = vec2((uv.x - 0.5) * 1.3, (uv.y - 0.45) * 1.6);
    img *= clamp(1.0 - 0.55 * dot(d, d), 0.25, 1.0);
    img = (1.0 - exp(-img * 1.35)) * 0.86 + 0.012;
    // static grain: hides 8-bit banding in the dark gradients
    vec3 p = fract(vec3(gl_FragCoord.x, res.y - gl_FragCoord.y, gl_FragCoord.x) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    img += (fract((p.x + p.y) * p.z) - 0.5) * 4.0 / 255.0;
    o = vec4(img * vec3(0.985, 0.99, 1.0), 1.0);
}
