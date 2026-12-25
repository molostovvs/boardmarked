#version 460
#extension GL_GOOGLE_include_directive : require
#include "terrain_line.glsl"
// The light of the terrain, averaged over a pixel of the 1/4 size image. The glow starts from it.
layout(location = 0) out vec4 o;

// Integral of the line profile clamp(1.5 - abs(x), 0, 1) from 0 to x
float area(float x) {
    float a = clamp(abs(x) - 0.5, 0.0, 1.0);
    return sign(x) * (min(abs(x), 0.5) + a - 0.5 * a * a);
}

// The same over a line at every whole g
float lines(float g, float unit) { return unit * (round(g) * 2.0 * area(0.5 / unit) + area((g - round(g)) / unit)); }

void main() {
    float g = line_coordinate(1.0 / gl_FragCoord.w);
    vec2 dg = vec2(dFdx(g), dFdy(g));
    float unit = line_unit(dg), w = max(abs(dg.x), abs(dg.y)) + 1e-6;
    float line = (lines(g + 0.5 * w, unit) - lines(g - 0.5 * w, unit)) / w;
    o = vec4(line * line_fade(unit) * v.x + v.y);
}
