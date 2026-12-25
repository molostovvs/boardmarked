#version 460
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
layout(binding = 3) uniform sampler2D spotTex;
layout(push_constant) uniform Size { vec2 res; };
layout(location = 0) in vec4 v;
layout(location = 0) out vec4 o;   // rb: light, g: how far out of focus

const float F = 1500.0, YAW = radians(13.0);   // as in scene.vert

void main() {
    float s = res.y / 1440.0;
    float z = 1.0 / gl_FragCoord.w;
    float cav = max(v.z, 0.0);                      // interpolation can reach below 0, and pow() is NaN there
    float along = z * (cos(YAW) - (gl_FragCoord.x - res.x * 0.45) / (F * s) * sin(YAW));
    float g = pow(along, 0.45) / (0.45 * 0.115);
    float gm = length(vec2(dFdx(g), dFdy(g))) * s + 1e-6;
    float line = clamp(1.0 - (abs(g - round(g)) / gm - 0.5), 0.0, 1.0) * (1.0 - smoothstep(0.5, 0.8, gm))
               * smoothstep(0.01, 0.07, v.w);   // edge-on lines would flicker as dotted pixels

    float lam = clamp(dot(normalize(vec3(v.xy, 1.0)), normalize(vec3(-0.55, 0.45, 0.70))), 0.0, 1.0);
    float fog = exp(-(z - 8.0) / 55.0);
    float spots = texture(spotTex, gl_FragCoord.xy / res).r;
    spots *= spots;

    float light = 1.5 * line * (0.22 + 0.78 * pow(lam, 1.6)) * (0.35 + 0.65 * cav) * (0.25 + 0.75 * fog)
                + 0.09 * lam * lam * lam * pow(cav, 1.5) * fog * (0.4 + 1.6 * spots);
    vec2 bytes = encode_light(light * (0.55 + 0.45 * cav));
    o = vec4(bytes.x, clamp((z - 35.0) / 50.0, 0.0, 1.0), bytes.y, 1.0);
}
