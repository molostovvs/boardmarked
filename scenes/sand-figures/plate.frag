const vec3 STEEL = vec3(0.041, 0.044, 0.051), PAPER = vec3(0.930, 0.918, 0.890);

float hash(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float brushed(vec2 pixel) {
    float x = pixel.x / 170.0 + 40.0 * hash(vec2(pixel.y, 3.0)), f = fract(x);
    return mix(hash(vec2(floor(x), pixel.y)), hash(vec2(floor(x) + 1.0, pixel.y)), f * f * (3.0 - 2.0 * f)) - 0.5;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, p = (uv * 2.0 - 1.0) * vec2(aspect(), 1.0);
    vec4 vibration = texture(iChannel0, uv);
    float unit = iResolution.y / 1440.0;
    float leaning_light = dot(vibration.yz, normalize(vec2(-0.6, 0.8))) / 12.0;
    float bulge = vibration.w * leaning_light;
    float sheen = lamp_light(p);

    vec3 steel = STEEL * (0.60 + 1.7 * sheen) * (1.0 + 0.40 * bulge + 0.28 * brushed(fragCoord / unit));
    vec3 paper = PAPER * (0.965 + 0.04 * sheen + 0.012 * bulge + 0.012 * (hash(floor(fragCoord / unit)) - 0.5));
    vec3 color = mix(steel, paper, iLight);
    fragColor = vec4(color + (hash(fragCoord) - 0.5) * 1.5 / 255.0, 1.0);
}
