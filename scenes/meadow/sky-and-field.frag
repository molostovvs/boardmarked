layout(location = 0) in vec3 color;

void mainImage(out vec4 fragColor, in vec2 fragCoord) { fragColor = vec4(color + grain(fragCoord) * 1.5 / 255.0, 1.0); }
