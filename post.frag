#version 430 core
layout(binding = 0) uniform sampler2D src;
layout(binding = 1) uniform sampler2D spotTex;
layout(binding = 2) uniform sampler2D q;      // 1/4 size, unblurred
layout(binding = 3) uniform sampler2D b1;     // 1/4 size, blurred
layout(binding = 4) uniform sampler2D b2;     // 1/16 size, blurred
uniform int mode;                             // 0 downsample x4, 1 blur, 2 composite
uniform vec2 dir;                             // blur direction in texels
uniform float sigma;
in vec2 uv;
out vec4 o;

void main() {
    if (mode == 0) {
        vec2 t = 1.0 / vec2(textureSize(src, 0));
        o = 0.25 * (texture(src, uv + t * vec2(-1, -1)) + texture(src, uv + t * vec2(1, -1))
                  + texture(src, uv + t * vec2(-1, 1)) + texture(src, uv + t * vec2(1, 1)));
        return;
    }
    if (mode == 1) {
        vec2 t = dir / vec2(textureSize(src, 0));
        float sum = 0.0, w = 0.0;
        for (int i = -5; i <= 5; i++) {
            float k = exp(-0.5 * float(i * i) / (sigma * sigma));
            sum += k * texture(src, uv + t * float(i)).r;
            w += k;
        }
        o = vec4(sum / w);
        return;
    }
    vec2 s = texelFetch(src, ivec2(gl_FragCoord.xy), 0).rg;
    float spots = texture(spotTex, vec2(uv.x, 1.0 - uv.y)).r;
    spots *= spots;
    float img = mix(s.r, texture(q, uv).r * 1.6, s.g);
    img += (texture(b1, uv).r * 0.9 + texture(b2, uv).r * 1.3) * (0.3 + 0.7 * spots);
    vec2 d = vec2((uv.x - 0.5) * 1.3, (0.55 - uv.y) * 1.6);
    img *= clamp(1.0 - 0.55 * dot(d, d), 0.25, 1.0);
    img = (1.0 - exp(-img * 1.35)) * 0.86 + 0.012;
    // static grain: hides 8-bit banding in the dark gradients
    vec3 p = fract(vec3(gl_FragCoord.xyx) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    img += (fract((p.x + p.y) * p.z) - 0.5) * 4.0 / 255.0;
    o = vec4(img * vec3(0.985, 0.99, 1.0), 1.0);
}
