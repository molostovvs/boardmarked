layout(location = 0) in vec2 place;
layout(location = 1) flat in vec4 ink;
layout(location = 2) flat in int word;
layout(location = 3) flat in float pixels_of_an_em;
layout(location = 0) out vec4 color;

const vec2 CELL = vec2(256.0, 56.0);
const int CELLS_ACROSS = 3;
const float EM_IN_CELL = 40.0, BASELINE = 0.66, HALF_X_HEIGHT = 0.2, REACH = 5.0;

void main() {
    int cell = word / 4, channel = word % 4;
    vec2 corner = vec2(cell % CELLS_ACROSS, cell / CELLS_ACROSS) * CELL;
    vec2 in_cell = vec2(0.5 * CELL.x + place.x * EM_IN_CELL, BASELINE * CELL.y - (place.y + HALF_X_HEIGHT) * EM_IN_CELL);
    in_cell = clamp(in_cell, vec2(0.5), CELL - 0.5);
    float from_edge = (texture(iChannel1, (corner + in_cell) / iChannelResolution[1].xy)[channel] * 2.0 - 1.0) * REACH;
    float alpha = clamp(from_edge * pixels_of_an_em / EM_IN_CELL + 0.5, 0.0, 1.0) * ink.a;
    color = vec4(ink.rgb * alpha, alpha);
}
