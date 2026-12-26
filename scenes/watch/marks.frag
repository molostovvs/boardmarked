layout(location = 0) in vec2 pixels_along_across;
layout(location = 1) flat in vec3 length_width_kind;
layout(location = 0) out vec4 color;

void main() {
    float along = pixels_along_across.x, size = length_width_kind.x, width = length_width_kind.y;
    int kind = int(length_width_kind.z);
    float beyond = max(max(-along, along - size), 0.0);
    float distance = length(vec2(beyond, pixels_along_across.y));
    float ink = clamp(0.5 * width + 0.5 - distance, 0.0, 1.0) * min(width, 1.0);
    if (kind == 1) ink *= 0.75 * dash_dot(along * world_pixel());
    if (kind == 2) ink = clamp(0.22 * along - abs(pixels_along_across.y) + 0.5, 0.0, 1.0) * step(along, size);
    ink = min(ink * param_contrast, 1.0) * iLight;
    color = vec4(param_color, 1.0) * ink;
}
