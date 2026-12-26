layout(location = 0) out vec4 ink;
layout(location = 1) out vec2 across;

void main() {
    int tokens_ago = gl_InstanceIndex - 1;
    float left_width = label_from(iChannel0, earlier_token(tokens_ago + 1), 0).width, right_width = label_from(iChannel0, earlier_token(tokens_ago), 0).width;
    float right_word = now().x - (part_of_token() + float(tokens_ago)) * column_width(), left_word = right_word - column_width();
    float left = left_word + (0.5 * left_width + ROOM_BESIDE_A_WORD) * em(), right = right_word - (0.5 * right_width + ROOM_BESIDE_A_WORD) * em();
    float half_width = 1.5 * line_width(), side = float(gl_VertexIndex & 1) * 2.0 - 1.0, reach = half_width + 0.7;
    across = vec2(side * reach, half_width);
    float age = float(tokens_ago) + part_of_token();
    float freshness = exp(-0.5 * max(age, 0.0)), written = tokens_ago < 0 ? line_takes_over() : 1.0;
    ink = vec4(mix(param_past * mix(0.7, 1.0, iLight), fresh_thread(), freshness), written * mix(0.25, 1.0, freshness));
    int corner = gl_VertexIndex >> 1;
    float soft = min(0.2 * em(), 0.5 * max(right - left, 0.0));
    float x = corner < 2 ? left + float(corner) * soft : max(left, right) - float(3 - corner) * soft;
    if (corner == 0 || corner == 3) ink.a = 0.0;
    gl_Position = on_screen(vec2(x, now().y + side * reach));
}
