const vec3 NIGHT = vec3(0.010, 0.011, 0.020);

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec3 haze = texture(iChannel0, fragCoord / iResolution.xy).rgb;
    fragColor = vec4(NIGHT + haze + grain(fragCoord) / 255.0, 1.0);
}
