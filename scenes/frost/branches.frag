layout(location = 0) in vec2 place;
layout(location = 1) in float light;
layout(location = 2) flat in vec4 shape;
layout(location = 3) flat in float fresh;
layout(location = 0) out vec4 color;

float plate(float half_width) {
    float pointed = min(half_width, (shape.x - place.x) * 0.8 + 1.0);
    float inside = 1.0 - abs(place.y) / max(pointed, 0.5);
    float tilt = 0.5 + 0.5 * shape.z * sign(place.y);
    return smoothstep(0.0, 0.5, inside) * (0.07 + 0.26 * tilt * tilt);
}

void main() {
    float half_pixel = half_pixel(), taper = mix(0.45, 1.0, clamp((shape.x - place.x) / 40.0, 0.0, 1.0));
    float half_width = shape.y * taper;
    float ridge = max(min(half_width, place.y + half_pixel) - max(-half_width, place.y - half_pixel), 0.0) / (2.0 * half_pixel);
    float ends = clamp(0.5 * (shape.x - place.x) / soft_end() + 0.5, 0.0, 1.0) * clamp(0.5 * place.x / soft_end() + 0.5, 0.0, 1.0);
    float flank = exp(-abs(place.y) / 1.6) * max(0.12 + 0.26 * shape.z * sign(place.y), 0.0);
    float ice = light * (ridge + flank + (shape.w > 0.0 ? plate(shape.w) : 0.0)) * ends;
    ice *= 1.0 + 1.6 * fresh * exp((place.x - shape.x) / 9.0);
    vec3 bright = mix(param_color, vec3(1.0), 0.75 * smoothstep(0.30, 0.9, ice));
    color = mix(vec4(bright * ice, 0.0), vec4(param_color, 1.0) * min(ice * 1.05, 0.9), iLight);
}
