#version 430 core
layout(binding = 1) uniform sampler2D spotTex;
uniform vec2 res;
in vec3 vN;
in float vV, vZ, vCav, vFace;
out vec2 o;               // r: light, g: how far out of focus

void main() {
    float s = res.y / 1440.0;
    float g = pow(vV, 0.45) / (0.45 * 0.115);
    float gm = length(vec2(dFdx(g), dFdy(g))) * s + 1e-6;
    float line = clamp(1.0 - (abs(g - round(g)) / gm - 0.5), 0.0, 1.0) * (1.0 - smoothstep(0.5, 0.8, gm))
               * smoothstep(0.01, 0.07, vFace);   // edge-on lines would flicker as dotted pixels

    float lam = clamp(dot(normalize(vN), normalize(vec3(-0.55, 0.45, 0.70))), 0.0, 1.0);
    float fog = exp(-(vZ - 8.0) / 55.0);
    float spots = texture(spotTex, vec2(gl_FragCoord.x, res.y - gl_FragCoord.y) / res).r;
    spots *= spots;

    float light = 1.5 * line * (0.22 + 0.78 * pow(lam, 1.6)) * (0.35 + 0.65 * vCav) * (0.25 + 0.75 * fog)
                + 0.09 * lam * lam * lam * pow(vCav, 1.5) * fog * (0.4 + 1.6 * spots);
    o = vec2(light * (0.55 + 0.45 * vCav), clamp((vZ - 35.0) / 50.0, 0.0, 1.0));
}
