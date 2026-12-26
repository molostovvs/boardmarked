void mainImage(out vec4 color, in vec2 pixel) {
    color = vec4(air_color() + grain(pixel) / 255.0, 1.0);
}
