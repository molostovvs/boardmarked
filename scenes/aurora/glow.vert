layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec3 light;

const int RAYS_PER_CURTAIN = 120;
const float HALF_WIDTH = 0.42;

void main() {
    Ray ray = ray_at(gl_InstanceIndex, RAYS_PER_CURTAIN);
    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    light = mix(param_color, param_crown, 0.25) * ray.light * ray.spacing / HALF_WIDTH;
    vec2 p = leaning(ray.foot + vec2(corner.x * HALF_WIDTH, (0.22 + 0.75 * corner.y) * ray.height));
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
