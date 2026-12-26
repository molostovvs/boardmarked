const vec3 PAPER = vec3(0.955, 0.945, 0.925);

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec2 echo = texture(iChannel0, fragCoord / iResolution.xy).rg;
    vec2 from_light = p - vec2(0.25, 0.10);
    float light = exp(-0.42 * dot(from_light, from_light));
    vec3 night = param_color * vec3(0.030, 0.035, 0.042) * (0.25 + light) + param_color * vec3(0.9, 0.97, 1.0) * (0.055 * echo.r + 0.050 * echo.g);
    vec3 paper = PAPER * (0.96 + 0.04 * light);
    paper = mix(paper, param_color, 0.085 * echo.r * (1.0 - 0.6 * echo.g));
    fragColor = vec4(mix(night, paper, iLight) + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
