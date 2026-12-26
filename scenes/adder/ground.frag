float grain(vec2 place) { return fract(52.9829189 * fract(dot(place, vec2(0.06711056, 0.00583715)))) - 0.5; }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = fragCoord / iResolution.xy;
    vec3 night = mix(vec3(0.020, 0.022, 0.032), vec3(0.040, 0.044, 0.060), p.y);
    vec3 day = mix(vec3(0.925, 0.905, 0.870), vec3(0.960, 0.945, 0.915), p.y);
    fragColor = vec4(mix(night, day, iLight) + grain(fragCoord) / 255.0, 1.0);
}
