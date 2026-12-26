layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec3 light;

const float NEAREST = 0.6, HAZE_RADIUS = 2.6;

void main() {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    Cell cell = nth_cell_from_near_to_far(gl_InstanceIndex);
    float z = cell.center.z;
    if (!cell.visible || z < NEAREST) return;
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    light = cell.color * fog(z) * param_haze * param_brightness * 0.5;
    vec2 p = (cell.center.xy + corner * HAZE_RADIUS) / z * FOCAL_LENGTH;
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
