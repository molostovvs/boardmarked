layout(location = 0) in vec2 from_center;
layout(location = 1) flat in float strength;
layout(location = 0) out vec4 color;

void main() {
    float light = strength * exp(-dot(from_center, from_center) / 1.6);
    color = mix(vec4(vec3(0.80, 0.78, 0.75), 0.0), vec4(0.30, 0.26, 0.22, 1.0) * 0.6, iLight) * light;
}
