layout(location = 0) out vec2 place;
layout(location = 1) flat out float light;

const int RAYS_PER_CURTAIN = 2400;
const float SOFTEST_EDGE = 0.10, HALF_WIDTH = 0.0075;

void main() {
    Ray ray = ray_at(gl_InstanceIndex, RAYS_PER_CURTAIN);
    float half_width = max(HALF_WIDTH, 2.5 * ray.spacing) + ray.edge_on_width;
    place = vec2((gl_VertexIndex & 1) * 2 - 1, (gl_VertexIndex >> 1) == 0 ? -SOFTEST_EDGE : 1.0);
    light = ray.light * ray.spacing / half_width;
    vec2 p = leaning(ray.foot + vec2(place.x * half_width, place.y * ray.height));
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, 1.0);
}
