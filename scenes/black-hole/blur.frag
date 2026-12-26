const int REACH = 7;

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy, texel = 1.0 / iResolution.xy;
    vec2 sum = vec2(0.0);
    float weights = 0.0;
    for (int y = -REACH; y <= REACH; y++) for (int x = -REACH; x <= REACH; x++) {
        float d = length(vec2(x, y)) / float(REACH + 1);
        float weight = exp(-4.0 * d) * max(1.0 - d, 0.0);
        sum += weight * texture(iChannel0, uv + vec2(x, y) * texel).rg;
        weights += weight;
    }
    fragColor = vec4(sum / weights, 0.0, 1.0);
}
