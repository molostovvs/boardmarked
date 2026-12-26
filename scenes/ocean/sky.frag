const float STAR_CELL = 90.0;

float star_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float stars(vec2 pixel) {
    vec2 cell = floor(pixel / STAR_CELL);
    vec2 center = (cell + 0.1 + 0.8 * vec2(star_hash(cell + 17.0), star_hash(cell + 53.0))) * STAR_CELL, d = pixel - center;
    float strength = star_hash(cell + 91.0);
    strength *= strength;
    return strength * strength * exp(-dot(d, d) / 1.7);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    vec3 direction = normalize(vec3(p.x, FOCAL_LENGTH, p.y - HORIZON)), moon = moon_direction();
    vec3 light = sky_light(direction, moon);
    float cloud = texture(iChannel0, fragCoord / iResolution.xy).r, up = max(direction.z, 0.0);
    float near_moon = max(dot(direction, moon), 0.0);
    near_moon = pow(near_moon, 10.0);
    float clear_sky = smoothstep(0.03, 0.20, up);
    vec3 clouds_at_night = light * 0.55 + moonlight() * vec3(0.80, 0.95, 1.12) * 0.085 * near_moon;
    vec3 clouds_in_the_morning = vec3(0.10, 0.10, 0.095);
    light += cloud * clear_sky * mix(clouds_at_night, clouds_in_the_morning, iLight);
    light += (1.0 - iLight) * 0.30 * stars(fragCoord * 1440.0 / iResolution.y) * (1.0 - cloud) * smoothstep(0.06, 0.25, up);
    fragColor = vec4(to_screen(light) + grain(fragCoord) * 1.5 / 255.0, 1.0);
}
