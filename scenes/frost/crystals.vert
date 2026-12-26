layout(location = 0) out vec2 place;
layout(location = 1) out vec2 along;
layout(location = 2) flat out vec3 size_and_strength;
layout(location = 3) flat out vec2 birth;
layout(location = 4) flat out uvec2 kind_and_number;

const float CELLS_PER_UNIT = 500.0, LONGEST = 160.0, LARGEST_CURVATURE = 0.06;
const int TEXELS_PER_PIECE = 3;
const uint SPINE = 0u, FEATHER = 2u;

vec4 texel(int number) {
    ivec2 size = textureSize(iChannel0, 0);
    return number < size.x * size.y ? texelFetch(iChannel0, ivec2(number % size.x, size.y - 1 - number / size.x), 0) : vec4(0.0);
}

float wide(vec2 bytes) { return dot(bytes, vec2(256.0, 1.0)) / 257.0; }

void main() {
    const float ROOM_FOR_SMOOTH_EDGE = 1.0, LAST_CORNER = 5.0;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    vec4 where = texel(gl_InstanceIndex * TEXELS_PER_PIECE), turn = texel(gl_InstanceIndex * TEXELS_PER_PIECE + 1), form = texel(gl_InstanceIndex * TEXELS_PER_PIECE + 2);
    float length_cells = form.g * LONGEST, tone = form.b;
    if (length_cells < 1.0) return;
    uint kind = uint(round(form.a * 255.0));
    vec2 base = vec2(wide(where.rg) * 5.2 - 2.6, wide(where.ba) * 2.3 - 1.15);
    float heading = wide(turn.rg) * TAU, curvature = (form.r * 2.0 - 1.0) * LARGEST_CURVATURE;
    float half_width = kind == FEATHER ? clamp(0.5 + 0.068 * length_cells, 1.1, 8.5) : kind == SPINE ? 0.7 : 0.5;

    float gone = mix(-ROOM_FOR_SMOOTH_EDGE, length_cells + ROOM_FOR_SMOOTH_EDGE, float(gl_VertexIndex >> 1) / LAST_CORNER), half_turn = 0.5 * curvature * gone;
    vec2 at = base + gone * (1.0 - half_turn * half_turn / 6.0) * vec2(cos(heading + half_turn), sin(heading + half_turn)) / CELLS_PER_UNIT;
    along = vec2(cos(heading + 2.0 * half_turn), sin(heading + 2.0 * half_turn));
    float across = (float(gl_VertexIndex & 1) * 2.0 - 1.0) * (half_width + ROOM_FOR_SMOOTH_EDGE);
    place = vec2(gone, across);
    size_and_strength = vec3(length_cells, half_width, (kind == FEATHER ? mix(0.62, 1.0, tone) : 1.0) * (1.0 - 0.72 * smoothstep(-0.1, 0.75, base.y)));
    birth = turn.ba;
    kind_and_number = uvec2(kind, gl_InstanceIndex);
    vec2 p = on_window(at + across / CELLS_PER_UNIT * vec2(-along.y, along.x));
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
