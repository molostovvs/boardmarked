float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}

float shadow_of_silk(vec2 pixel) {
    vec2 place = vec2(pixel.x, iResolution.y - pixel.y) / short_side();
    if (is_portrait()) place = vec2(place.y, 1.0 - place.x);
    float along = place.x / cloth_length(), upper_edge = on_cloth(along, 0.0).y, lower_edge = on_cloth(along, 1.0).y;
    return smoothstep(-0.03, 0.09, place.y - upper_edge) * smoothstep(0.10, -0.02, place.y - lower_edge);
}

void mainImage(out vec4 color, in vec2 pixel) {
    vec3 night = vec3(0.020, 0.023, 0.031), day = vec3(0.957, 0.947, 0.927);
    day *= 1.0 - vec3(0.075, 0.085, 0.095) * shadow_of_silk(pixel);
    color = vec4(mix(night, day, iLight) + grain(pixel) / 255.0, 1.0);
}
