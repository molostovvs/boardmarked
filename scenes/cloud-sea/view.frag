const float STAR_CELL = 80.0;

float stars(vec2 pixel) {
    vec2 cell = floor(pixel / STAR_CELL);
    ivec2 id = ivec2(cell);
    vec2 center = (cell + 0.1 + 0.8 * vec2(hash(id + 500), hash(id + 900))) * STAR_CELL;
    vec2 d = pixel - center;
    return pow(hash(id + 1300), 6.0) * exp(-dot(d, d) / 1.6);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec3 color;
    if (p.y < HORIZON) color = texture(iChannel0, fragCoord / iResolution.xy).rgb;
    else {
        color = sky(p);
        color += (1.0 - iLight) * 0.75 * vec3(0.85, 0.9, 1.0) * stars(fragCoord * 1440.0 / iResolution.y) * smoothstep(0.05, 0.5, p.y - HORIZON);
    }
    fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
