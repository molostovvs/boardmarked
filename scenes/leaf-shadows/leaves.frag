layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 layer_mask;
layout(location = 2) flat in vec3 shape;
layout(location = 0) out vec4 coverage;

const float STALK_HALF_WIDTH = 0.0016;

void main() {
    float t = clamp(place.y, 0.0, 1.0);
    float blade = 0.96 * pow(t, 0.52) * pow(1.0 - t, 1.25);
    float x = place.x - shape.z * 4.0 * t * (1.0 - t);
    float inside = min((blade - abs(x)) * shape.x, (1.0 - place.y) * shape.y) + 0.5;
    float stalk = place.y < 0.05 ? 0.7 * clamp(1.0 - abs(place.x) * shape.x, 0.0, 1.0) : 0.0;
    coverage = layer_mask * max(clamp(inside, 0.0, 1.0), stalk);
}
