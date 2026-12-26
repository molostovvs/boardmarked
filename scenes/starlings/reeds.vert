layout(location = 0) out vec2 place;
layout(location = 1) flat out vec4 ink;
layout(location = 2) flat out vec2 kind;

const int PIECES = 8;
const float SHORTEST = 0.055, FULL_GROWN = 0.20;
const vec3 REED_AT_DUSK = vec3(0.016, 0.016, 0.021), REED_BY_DAY = vec3(0.400, 0.395, 0.385);

void main() {
    vec4 r = random(uint(gl_InstanceIndex) + 900000u), more = random(uint(gl_InstanceIndex) + 950000u);
    float aspect = iResolution.x / iResolution.y;
    float root = (r.x * 2.0 - 1.0) * 1.02 * aspect;
    float thicket = smoothstep(0.42, 0.85, noise(vec2(root * 0.9 + 5.0, 31.0)));
    float tuft = noise(vec2(root * 7.0, 33.0));
    if (r.y > 0.25 + 0.75 * thicket || thicket < 0.02) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    bool is_leaf = more.x < 0.45;
    float height = (0.07 + 0.27 * thicket) * (0.55 + 0.55 * tuft) * (is_leaf ? 0.40 + 0.4 * more.y : 0.55 + 0.55 * more.y);

    if (height < SHORTEST) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float up = float(gl_VertexIndex >> 1) / float(PIECES), side = float(gl_VertexIndex & 1) * 2.0 - 1.0;
    float gust = sin(turns(300) - 1.8 * root + r.z * 1.5) + 0.5 * sin(turns(467) - 3.1 * root + r.w * 3.0);
    float lean = (r.z - 0.42) * (is_leaf ? 1.1 : 0.22) + 0.035 * gust;
    float bend = lean * up * up;
    float half_width = is_leaf ? 0.0030 * (1.0 - up * up) + 0.0004 : 0.0011 * (1.3 - 0.6 * up);
    float plume = is_leaf ? 0.0 : smoothstep(0.74, 0.80, up);
    if (plume > 0.0) half_width += plume * 0.0085 * (1.02 - up) / 0.22 * (0.6 + 0.6 * more.z) * min(height / FULL_GROWN, 1.0);
    vec2 at = vec2(root + height * bend + side * half_width, -1.02 + height * up * (1.0 - 0.25 * bend * bend));

    place = vec2(side, up);
    kind = vec2(is_leaf ? 0.0 : 1.0, more.w);
    ink = vec4(mix(REED_AT_DUSK, REED_BY_DAY + 0.12 * more.y, iLight), 1.0);
    gl_Position = vec4(at.x / aspect, at.y, 0.0, 1.0);
}
