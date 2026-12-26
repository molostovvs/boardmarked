layout(location = 0) in vec4 ink;
layout(location = 1) in vec2 across;
layout(location = 2) in float traveller;
layout(location = 0) out vec4 color;

float headlight() {
    const float RADIUS = 2.0, SHARE_ON_THE_ROAD = 0.45, FEWEST_PIXELS_APART = 9.0;
    int number = int(floor(traveller));
    float per_pixel = max(fwidth(traveller), 1e-5), radius = RADIUS * max(pixels_of_1440(), 0.6);
    float seed = hash(ivec2(number % TRAVELLERS_IN_A_LOOP, 11));
    if (seed > SHARE_ON_THE_ROAD) return 0.0;
    float along = (fract(traveller) - 0.3 - 0.4 * seed / SHARE_ON_THE_ROAD) / per_pixel;
    float apart = smoothstep(FEWEST_PIXELS_APART, 3.0 * FEWEST_PIXELS_APART, 1.0 / per_pixel), wide_road = smoothstep(0.65, 1.3, across.y);
    float slow_enough = 1.0 - smoothstep(0.1, 0.3, iTimeDelta);
    return apart * wide_road * slow_enough * exp(-(along * along + across.x * across.x) / (radius * radius));
}

void main() {
    float cover = clamp(across.y + 0.5 - abs(across.x), 0.0, 1.0) * ink.a;
    vec3 light = iLight < 1.0 ? (1.0 - iLight) * FIRST_LIGHT * headlight() * ink.a : vec3(0.0);
    color = vec4(ink.rgb * cover + 0.55 * light, cover);
}
