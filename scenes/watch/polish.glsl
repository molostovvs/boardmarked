const vec2 GROOVES_OF_RECESS = vec2(0.944, 0.33);
const float MOST_LAMPLIGHT = 0.30, MOST_STEADY_LIGHT = 0.25;

struct Polish { vec2 along_grooves; float lamplight; float steady_light; };

vec4 packed(Polish polish) { return vec4(polish.along_grooves * 0.5 + 0.5, polish.lamplight / MOST_LAMPLIGHT, polish.steady_light / MOST_STEADY_LIGHT); }
Polish unpacked(vec4 texel) { return Polish(texel.xy * 2.0 - 1.0, texel.z * MOST_LAMPLIGHT, texel.w * MOST_STEADY_LIGHT); }

float recess(vec2 p) {
    float d = min(length(p - BALANCE) - 1.04, length(p - PLACE[ESCAPE]) - 0.70);
    return min(d, length(p - PALLETS) - 0.42);
}
