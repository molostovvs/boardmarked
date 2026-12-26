layout(location = 0) out vec2 pixels_from_middle;
layout(location = 1) flat out vec4 shine;
layout(location = 2) flat out vec2 half_length_and_radius;

const float KUIPER_SHARE = 0.18, OPEN_SHUTTER = 0.5;

void main() {
    uint seed = uint(gl_InstanceIndex) * 3u + 200000u;
    vec3 r = random(seed), s = random(seed + 1u), t = random(seed + 2u);
    bool kuiper = r.x < KUIPER_SHARE;
    float spread = s.x + s.y - 1.0;
    float axis_in_earths = 2.72 + 0.62 * spread;
    float gap = axis_in_earths - 2.5;
    axis_in_earths += 0.05 * sign(gap) * smoothstep(0.09, 0.0, abs(gap));
    Orbit o;
    o.size = kuiper ? 6.05 + 0.55 * spread : sqrt(axis_in_earths);
    o.turns = kuiper ? 1 : int(round(330.0 / pow(axis_in_earths, 1.5)));
    o.eccentricity = 0.13 * s.z;
    o.inclination = 9.0 * t.x * t.x;
    o.node = 360.0 * t.y;
    o.perihelion = 360.0 * t.z;
    float phase = phase_of(o.turns) + r.y, exposed = OPEN_SHUTTER * iTimeDelta * float(o.turns) / float(LOOP_SECONDS);
    vec3 place = on_orbit(o, eccentric_anomaly(TAU * phase, o.eccentricity));
    vec3 place_before = on_orbit(o, eccentric_anomaly(TAU * (phase - exposed), o.eccentricity));
    Camera c = camera();
    vec3 view = seen(c, place), view_before = seen(c, place_before);
    pixels_from_middle = vec2(0.0);
    half_length_and_radius = vec2(0.0, 1.0);
    gl_Position = NOWHERE;
    shine = vec4(0.0);
    if (min(view.z, view_before.z) < 0.25) return;
    float size = 0.0014 + 0.0026 * pow(r.z, 9.0);
    float radius = size * FOCAL_LENGTH / view.z / pixel_size();
    float drawn = max(radius, 1.35 * line_scale());
    float strength = min(radius * radius / (drawn * drawn), 1.0) * smoothstep(0.25, 0.8, view.z);
    float lit = 0.72 + 0.28 * dot(normalize(-place), normalize(c.eye - place));
    vec3 stone = mix(vec3(0.62, 0.57, 0.51), vec3(0.52, 0.54, 0.57), s.x);
    shine = light_or_ink(stone * strength * lit * (kuiper ? 0.55 : 0.75), INK, 0.62 * strength);
    vec2 head = projected(view), streak = head - projected(view_before);
    float half_length = 0.5 * length(streak) / pixel_size(), edge = drawn + 0.6;
    shine /= 1.0 + 1.3 * half_length / edge;
    vec2 along = normalize(streak + vec2(1e-7, 0.0)), across = vec2(-along.y, along.x);
    pixels_from_middle = corner_of_quad(gl_VertexIndex) * vec2(half_length + edge, edge);
    half_length_and_radius = vec2(half_length, edge);
    vec2 from_middle = along * pixels_from_middle.x + across * pixels_from_middle.y;
    gl_Position = clip_from_screen(head - 0.5 * streak + from_middle * pixel_size());
}
