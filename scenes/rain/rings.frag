layout(location = 0) in vec2 from_center;
layout(location = 1) flat in vec4 wave;
layout(location = 0) out vec4 slope;

const float STEEPEST = 0.62, REBOUND_SECONDS = 0.75, REBOUND_STRENGTH = 0.65;

float ring(float distance_to_crest) {
    float x = distance_to_crest * wave.w;
    return cos(distance_to_crest * wave.y) * exp(-0.9 * x * x);
}

void main() {
    float radius = length(from_center), age = wave.x;
    float steep = ring(radius - RING_SPEED * age);
    if (age > REBOUND_SECONDS) steep += REBOUND_STRENGTH * ring(radius - RING_SPEED * (age - REBOUND_SECONDS));
    steep *= STEEPEST * wave.z / (1.0 + 4.0 * radius);
    slope = vec4(from_center / max(radius, 1e-4) * steep, 0.0, 1.0);
}
