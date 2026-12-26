#include "distance.glsl"
layout(location = 0) out vec3 color;

const int COLUMNS = 100, ROWS_OF_SKY = 60, ROWS_OF_FIELD = 40;
const float BELOW_THE_CREST = HORIZON - 0.018;

float distance_on_screen(float y) { return FOCAL_LENGTH * (EYE_HEIGHT - FIELD_TOP_HEIGHT) / (HORIZON - y); }
float height_on_screen(float distance) { return HORIZON - FOCAL_LENGTH * (EYE_HEIGHT - FIELD_TOP_HEIGHT) / distance; }

void main() {
    float x = (float(gl_VertexIndex >> 1) / float(COLUMNS) * 2.0 - 1.0) * aspect();
    int row = gl_InstanceIndex + (gl_VertexIndex & 1);
    vec2 p;
    if (gl_InstanceIndex < ROWS_OF_SKY) {
        float up = float(row) / float(ROWS_OF_SKY);
        p = vec2(x, mix(BELOW_THE_CREST, 1.0, up * mix(0.12, 1.0, up * up)));
        color = in_mist(sky(p), p.y - crest(x));
    } else {
        float near = distance_on_screen(-1.0), far = distance_on_screen(TOP_OF_THE_SMOOTH_FIELD), back = float(row - ROWS_OF_SKY) / float(ROWS_OF_FIELD);
        p = vec2(x, back == 1.0 ? TOP_OF_THE_SMOOTH_FIELD : height_on_screen(mix(near, far, back)));
        color = field(p);
    }
    gl_Position = on_screen(p);
}
