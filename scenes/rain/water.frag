const float NIGHT_NEAR = 0.065, NIGHT_FAR = 0.200;
const vec3 NIGHT_TINT = vec3(0.75, 0.95, 1.15);

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 place = fragCoord / iResolution.xy;
    float from_middle = place.x * 2.0 - 1.0;
    float sky = place.y * place.y * (1.0 - 0.5 * from_middle * from_middle);
    vec3 water = NIGHT_TINT * param_color * param_color * param_color * mix(NIGHT_NEAR, NIGHT_FAR, sky);
    fragColor = vec4(water + grain(fragCoord) * 2.0 / 255.0, 1.0);
}
