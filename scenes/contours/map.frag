layout(location = 0) in vec3 height;
layout(location = 1) in vec2 place;
layout(location = 0) out vec4 color;

void main() {
    float unit = iResolution.y / 1440.0;
    float spacing = 6.0 / float(param_levels);                  // almost all heights are between -3 and 3
    float h = height.x / spacing, steep = length(height.yz) / spacing + 1e-5;
    float level = round(h), index = mod(level, 5.0) == 0.0 ? 1.0 : 0.0;
    float d = abs(h - level) / steep;                           // pixels to the line
    float half_width = (0.60 + 0.45 * index) * unit;
    // A summit or a pass at the height of a line would become a blot: the ground is too flat there for a line.
    float line = clamp(half_width + 0.5 - d, 0.0, 1.0) * smoothstep(0.0, 0.004, steep * unit);

    // Light from the upper left: slopes that face it are brighter.
    float facing = dot(height.yz, normalize(vec2(1.0, -1.0))) / (length(height.yz) + 1e-5);
    float light = line * (0.34 + 0.36 * index) * (0.72 + 0.55 * facing);
    light += 0.030 + 0.020 * height.x + 0.055 * facing * smoothstep(0.0, 0.012, length(height.yz) * iResolution.y / 1440.0);
    light *= 1.0 - 0.45 * dot(place * vec2(0.8, 0.7), place * vec2(0.8, 0.7));
    vec3 p = fract(gl_FragCoord.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    light += (fract((p.x + p.y) * p.z) - 0.5) * 2.0 / 255.0;
    color = vec4(light * param_color, 1.0);
}
