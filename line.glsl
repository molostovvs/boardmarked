// The lines on the terrain, shared by scene.frag and small.frag.
layout(push_constant) uniform Size { vec2 res; };
layout(location = 0) in vec3 v;    // brightness of a line, of the surface, facing

const float F = 1500.0, YAW = radians(13.0);   // as in scene.vert

// Coordinate across the lines, with a line at every whole number. z is the depth of this pixel.
float line_coordinate(float z) {
    float along = z * (cos(YAW) - (gl_FragCoord.x - res.x * 0.45) / (F * res.y / 1440.0) * sin(YAW));
    // helper pixels beside an edge-on triangle can reach behind the camera; one NaN would spread through the blurs
    return pow(clamp(along, 0.01, 1000.0), 0.45) / (0.45 * 0.115);
}

// Half the width of a line in units of the coordinate
float line_unit(vec2 dg) { return length(dg) * res.y / 1440.0 + 1e-6; }

// Lines fade where they get too dense; edge-on ones would flicker as dotted pixels
float line_fade(float unit) { return (1.0 - smoothstep(0.5, 0.8, unit)) * smoothstep(0.01, 0.07, v.z); }
