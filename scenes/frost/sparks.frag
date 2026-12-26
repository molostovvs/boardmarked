layout(location = 0) in vec2 corner;
layout(location = 1) flat in float light;
layout(location = 0) out vec4 color;

void main() {
    float from_center = dot(corner, corner) * 100.0;
    float spark = light * (exp(-from_center / 2.2) + 0.20 * exp(-from_center / 20.0));
    color = vec4(mix(vec3(0.92, 0.97, 1.0), vec3(1.0), iLight), iLight) * min(spark, 1.0);
}
