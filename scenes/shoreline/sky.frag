void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    float up = fragCoord.y - param_horizon * iResolution.y;
    vec3 air = texture(iChannel0, fragCoord / iResolution.xy).rgb;
    vec3 far_sea = mix(air * vec3(0.72, 0.78, 0.94), mix(air, vec3(0.90, 0.92, 0.91), 0.35), iLight);
    fragColor = vec4(mix(far_sea, air, clamp(up + 0.5, 0.0, 1.0)) + grain(fragCoord) * 2.0 / 255.0, 1.0);
}
