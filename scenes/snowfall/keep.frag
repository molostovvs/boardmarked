layout(location = 0) out vec4 color;

void main() { color = iFrame == 0 ? vec4(0.0) : texelFetch(iChannel0, ivec2(gl_FragCoord.xy), 0); }
