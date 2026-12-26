#include "land.glsl"

const float MEADOWS_IN_A_TILE = 10.0, METERS_OF_A_MEADOW = 88.0;

float treeline(float meters, int layer) {
    if (layer != FAR_HILLS && layer != HILLS) return 0.0;
    float cover = smoothstep(0.30, 0.70, along_track(meters, 440.0, 60 + layer));
    return cover * (5.0 + 5.0 * along_track(meters, 11.0, 80 + layer) + 3.0 * along_track(meters, 4.8, 90 + layer));
}

vec4 terrain(int layer) {
    float soft = 1.2 * pixel_meters;
    if (layer <= HILLS) return vec4(in_mist(ink(), place.y + world.y), 1.0) * (place.y < -soft ? 1.0 : below(treeline(world.x, layer), place.y, soft));
    float down = -place.y, cover = below(0.0, place.y, soft);
    float meadows = textureLod(iChannel1, vec2(world.x + 1.5 * down, 3.5 * down) / (MEADOWS_IN_A_TILE * METERS_OF_A_MEADOW), 0.0).g - 0.5;
    vec3 meadow = ink() * mix(1.7, 1.12, iLight) * (1.0 + mix(0.9, 0.16, iLight) * 1.6 * meadows);
    vec3 color = mix(meadow, ink(), smoothstep(3.0, 0.0, down));
    return vec4(in_mist(color, place.y + world.y), 1.0) * cover;
}

vec4 far_light() {
    vec2 d = place - vec2(0.0, trait.y);
    float r = length(d) / trait.x, core = exp(-dot(d, d) / pow(1.25 * pixel_meters + 0.35, 2.0)), halo = pow(max(1.0 - r, 0.0), 4.0);
    return lit(vec4(0.0), trait.z * (lamp_light(0.2) * 0.75 * core + param_lamps * 0.20 * halo));
}

void main() {
    int layer = what.y;
    vec4 color = vec4(0.0);
    switch (what.x) {
        case TERRAIN: color = terrain(layer); break;
        case GLOW: color = glow(); break;
        case LIGHT: color = far_light(); break;
        case TREE: color = tree(); break;
        case MIST: color = mist(layer); break;
    }
    draw(color);
}
