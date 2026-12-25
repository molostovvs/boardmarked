#version 460
// The passes that make the glow. The constants select one, so each pipeline holds only its own code.
layout(constant_id = 0) const int MODE = 0;
layout(constant_id = 1) const float DX = 0.0;       // blur direction in texels
layout(constant_id = 2) const float DY = 0.0;
layout(constant_id = 3) const float SIGMA = 1.0;
const int SHRINK = 0, BLUR = 1;                     // else combine
layout(set = 0, binding = 3) uniform sampler2D spotTex;
layout(set = 1, binding = 0) uniform sampler2D src;
layout(set = 1, binding = 1) uniform sampler2D sharp;   // combine: 1/4 size, unblurred
layout(set = 1, binding = 2) uniform sampler2D wide;    // combine: 1/16 size, blurred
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
    if (MODE == SHRINK) {                           // 4 x 4 texels to one, and blur across
        vec2 t = 1.0 / vec2(textureSize(src, 0));
        float sum = 0.0, w = 0.0;
        for (int i = -5; i <= 5; i++) {
            float k = exp(-0.5 * float(i * i) / (SIGMA * SIGMA)), x = float(i) * 4.0;
            sum += 0.25 * k * (texture(src, uv + t * vec2(x - 1.0, -1)).r + texture(src, uv + t * vec2(x + 1.0, -1)).r
                             + texture(src, uv + t * vec2(x - 1.0, 1)).r + texture(src, uv + t * vec2(x + 1.0, 1)).r);
            w += k;
        }
        o = vec4(sum / w);
        return;
    }
    if (MODE == BLUR) {
        o = vec4(blur());
        return;
    }
    float spots = texture(spotTex, uv).r;
    spots *= spots;
    o.r = texture(sharp, uv).r * 1.6;                                              // out of focus terrain
    o.g = (blur() * 0.9 + texture(wide, uv).r * 1.3) * (0.3 + 0.7 * spots);        // light around bright terrain
}
