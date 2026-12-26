layout(location = 0) out vec2 place;
layout(location = 1) flat out int body;
layout(location = 2) flat out float radius_in_pixels;
layout(location = 3) flat out vec3 to_sun;
layout(location = 4) flat out mat3 surface_from_frame;

const float REACH_OF_RINGS = 2.32;

const vec3 POLE[BODIES] = vec3[](vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, 1.0), vec3(0.02, 0.03, 1.0), vec3(0.0, 0.398, 0.917), vec3(0.32, -0.28, 0.905),
    vec3(0.03, 0.04, 0.999), vec3(0.09, 0.44, 0.893), vec3(-0.95, 0.27, -0.13), vec3(0.35, -0.32, 0.88), vec3(0.0, 0.0, 1.0));
const int SPINS[BODIES] = int[](90, 60, 40, 290, 280, 330, 350, 240, 230, 100);

int body_by_distance(Camera c, int rank) {
    float depth[BODIES];
    for (int i = 0; i < BODIES; i++) depth[i] = seen(c, place_of(i)).z;
    for (int i = 0; i < BODIES; i++) {
        int farther = 0;
        for (int k = 0; k < BODIES; k++) if (depth[k] > depth[i] || (depth[k] == depth[i] && k < i)) farther++;
        if (farther == rank) return i;
    }
    return 0;
}

void main() {
    Camera c = camera();
    body = body_by_distance(c, gl_InstanceIndex);
    vec3 center = place_of(body), view = seen(c, center);
    float radius = RADIUS[body] * (body == SUN ? 1.0 : param_planet_size);
    vec3 backward = -normalize(center - c.eye);
    vec3 right = normalize(cross(c.up, backward)), up = cross(backward, right);
    vec3 pole = normalize(POLE[body]), side = normalize(cross(pole, vec3(1.0, 0.0, 0.0))), front = cross(pole, side);
    float spin = TAU * phase_of(SPINS[body]);
    vec3 first = side * cos(spin) + front * sin(spin), second = front * cos(spin) - side * sin(spin);
    surface_from_frame = transpose(mat3(first, second, pole)) * mat3(right, up, backward);
    vec3 sunward = normalize(-center + vec3(0.0, 0.0, 1e-6));
    to_sun = vec3(dot(sunward, right), dot(sunward, up), dot(sunward, backward));

    float on_screen = FOCAL_LENGTH * radius / view.z;
    radius_in_pixels = on_screen / pixel_size();
    float reach = (body == SATURN ? REACH_OF_RINGS : 1.0) + 2.0 / radius_in_pixels;
    place = corner_of_quad(gl_VertexIndex) * reach;
    gl_Position = view.z < 0.3 ? NOWHERE : clip_from_screen(projected(view) + place * on_screen);
}
