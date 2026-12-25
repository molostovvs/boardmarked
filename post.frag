#version 460
// The passes after the terrain. The constants select one, so each pipeline holds only its own code.
layout(constant_id = 0) const int MODE = 0;
layout(constant_id = 1) const float DX = 0.0;       // blur direction in texels
layout(constant_id = 2) const float DY = 0.0;
layout(constant_id = 3) const float SIGMA = 1.0;
const int DOWNSAMPLE = 0, GAUSS = 1, COMBINE = 2;   // else composite
layout(binding = 3) uniform sampler2D spotTex;
layout(set = 1, binding = 0) uniform sampler2D src;
layout(set = 1, binding = 1) uniform sampler2D sharp;   // combine: 1/4 size, unblurred; composite: the glow
layout(set = 1, binding = 2) uniform sampler2D wide;    // combine: 1/16 size, blurred
layout(push_constant) uniform Size { vec2 res; };
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;

// 11-tap Gaussian in 7 fetches: a bilinear fetch between two texels weighs both
float blur() {
    vec2 t = vec2(DX, DY) / vec2(textureSize(src, 0));
    vec3 near = exp(-0.5 * vec3(1, 9, 25) / (SIGMA * SIGMA)), far = vec3(exp(-0.5 * vec2(4, 16) / (SIGMA * SIGMA)), 0);
    vec3 w = near + far, at = vec3(1, 3, 5) + far / w;
    float sum = texture(src, uv).r;
    for (int i = 0; i < 3; i++) sum += w[i] * (texture(src, uv + t * at[i]).r + texture(src, uv - t * at[i]).r);
    return sum / (1.0 + 2.0 * (w.x + w.y + w.z));
}

void main() {
    if (MODE == DOWNSAMPLE) {                       // 4 x 4 texels to one
        vec2 t = 1.0 / vec2(textureSize(src, 0));
        o = 0.25 * (texture(src, uv + t * vec2(-1, -1)) + texture(src, uv + t * vec2(1, -1))
                  + texture(src, uv + t * vec2(-1, 1)) + texture(src, uv + t * vec2(1, 1)));
        return;
    }
    if (MODE == GAUSS) {
        o = vec4(blur());
        return;
    }
    if (MODE == COMBINE) {
        float spots = texture(spotTex, uv).r;
        spots *= spots;
        o.r = texture(sharp, uv).r * 1.6;                                             // out of focus terrain
        o.g = (blur() * 0.9 + texture(wide, uv).r * 1.3) * (0.3 + 0.7 * spots);     // light around bright terrain
        return;
    }
    vec2 s = texelFetch(src, ivec2(gl_FragCoord.xy), 0).rg, glow = texture(sharp, uv).rg;
    float img = mix(s.r, glow.r, s.g) + glow.g;
    vec2 d = vec2((uv.x - 0.5) * 1.3, (uv.y - 0.45) * 1.6);
    img *= clamp(1.0 - 0.55 * dot(d, d), 0.25, 1.0);
    img = (1.0 - exp(-img * 1.35)) * 0.86 + 0.012;
    // static grain: hides 8-bit banding in the dark gradients
    vec3 p = fract(vec3(gl_FragCoord.x, res.y - gl_FragCoord.y, gl_FragCoord.x) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    img += (fract((p.x + p.y) * p.z) - 0.5) * 4.0 / 255.0;
    o = vec4(img * vec3(0.985, 0.99, 1.0), 1.0);
}
