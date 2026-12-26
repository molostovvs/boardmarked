layout(location = 0) out vec2 place;
layout(location = 1) out float opacity;

const int RADII = 140, CORNERS_PER_EDGE = 121;
const float INNERMOST = 1.23, OUTERMOST_MEASURED = 2.21, OUTER_EDGE = 3.0;

const float OPACITY[RADII] = float[](
    .00, .02, .04, .03, .04, .09, .03, .08, .05, .06, .06, .06, .10, .07, .09, .09, .10, .09, .11, .11,
    .11, .12, .09, .09, .09, .21, .08, .11, .09, .20, .05, .11, .05, .07, .16, .07, .08, .13, .15, .15,
    .11, .14, .36, .77, .71, .61, .59, .59, .53, .51, .57, .58, .56, .63, .52, .56, .56, .58, .64, .80,
    .76, .84, .93, .89, .83, .74, .82, .72, .76, .75, .80, .88, .90, .90, .90, .91, .87, .90, .89, .90,
    .87, .88, .87, .88, .86, .86, .81, .84, .82, .78, .81, .78, .78, .75, .77, .77, .81, .82, .86, .88,
    .77, .64, .28, .08, .08, .06, .08, .04, .08, .15, .19, .12, .15, .35, .63, .56, .57, .56, .49, .44,
    .41, .41, .40, .39, .38, .37, .37, .36, .36, .35, .34, .34, .35, .39, .35, .34, .41, .39, .35, .36);

void main() {
    int ring = gl_InstanceIndex + (gl_VertexIndex & 1);
    float u = float(gl_VertexIndex >> 1) / float(CORNERS_PER_EDGE - 1) * 2.0 - 1.0;
    float angle = 0.5 * TAU * u * abs(u);
    bool measured = ring < RADII;
    float r = measured ? mix(INNERMOST, OUTERMOST_MEASURED, float(ring) / float(RADII - 1)) : OUTER_EDGE;
    opacity = measured ? OPACITY[ring] : 0.0;
    place = r * vec2(-sin(angle), -cos(angle));
    vec3 p = on_screen(vec3(place, 0.0));
    gl_Position = vec4(p.x * iResolution.y / iResolution.x, p.y, 0.0, p.z);
}
