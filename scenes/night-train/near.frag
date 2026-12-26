#include "land.glsl"

vec4 wires(int layer) {
    int span = int(floor(world.x / METERS_BETWEEN_POLES));
    float u = fract(world.x / METERS_BETWEEN_POLES), strung = line_between_poles(span), standing = max(strung, line_between_poles(u < 0.5 ? span - 1 : span + 1));
    if (standing == 0.0) return vec4(0.0);
    float top = PLAIN + POLE_HEIGHT;
    float from_pole = (u < 0.5 ? u : u - 1.0) * METERS_BETWEEN_POLES, sag = 1.5 * 4.0 * u * (1.0 - u), soft = 1.3 * pixel_meters + 0.5 * meters_of_motion_blur();
    float cover = 0.0;
    for (int i = 0; i < 3; i++) {
        float wire = top - 0.15 - 0.5 * abs(float(i) - 1.0) - sag * (1.0 + 0.05 * float(i));
        cover = max(cover, 0.34 * smoothstep(1.5 * pixel_meters, 0.3 * pixel_meters, abs(world.y - wire)));
    }
    float thin = min(1.0, 0.13 / soft);
    float pole = within(from_pole, 0.12, soft) * below(top, world.y, soft) * mix(thin, 1.0, 0.5);
    pole = max(pole, within(from_pole, 0.75, soft) * within(world.y - top + 0.65, 0.07, 1.3 * pixel_meters) * 0.6);
    return vec4(in_mist(ink(), world.y), 1.0) * max(cover * strung, pole * standing);
}

vec4 embankment(int layer) {
    float smear = 0.35 + meters_of_motion_blur(), x = world.x;
    float height = EMBANKMENT_TOP - 0.45 + 0.55 * along_track(x, 12.0, 140) + 0.45 * along_track(x, 3.3, 141) * smoothstep(5.0, 1.5, smear)
        + 0.26 * along_track(x, 0.55, 142) * smoothstep(0.9, 0.45, smear);
    float cover = smoothstep(-0.16, 0.16, height - world.y);
    float blades = noise_on_track(vec2(x, world.y * 0.6), 1.1) - 0.5, tufts = noise_on_track(vec2(x, world.y * 2.0), 3.3) - 0.5;
    vec3 color = mix(vec3(0.021, 0.027, 0.034), vec3(0.480, 0.525, 0.545), iLight) * (1.0 + mix(0.9, 0.12, iLight) * (0.5 * blades * smoothstep(1.2, 0.3, smear) + tufts));
    color = mix(color, mist_here, 0.04 + 0.16 * smoothstep(0.35, -0.1, height - world.y));
    return vec4(color, 1.0) * cover;
}

void main() {
    int layer = what.y;
    vec4 color = vec4(0.0);
    switch (what.x) {
        case TREE: color = tree(); break;
        case WIRES: color = wires(layer); break;
        case MIST: color = mist(layer); break;
        case BANK: color = embankment(layer); break;
    }
    draw(color);
}
