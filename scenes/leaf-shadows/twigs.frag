layout(location = 0) in float across;
layout(location = 1) flat in vec4 layer_mask;
layout(location = 2) in float half_width_pixels;
layout(location = 0) out vec4 coverage;

void main() { coverage = layer_mask * clamp(half_width_pixels - abs(across) + 0.5, 0.0, min(1.0, 2.0 * half_width_pixels)); }
