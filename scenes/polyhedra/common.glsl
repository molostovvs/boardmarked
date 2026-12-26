const float TAU = 6.2831853, LOOP_SECONDS = 1440.0;
const vec2 SOLID_PLACE = vec2(-0.30, 0.03);
const vec3 LAMP = vec3(-3.4, 3.6, 3.2);

float grain(vec2 pixel) {
    vec3 p = fract(pixel.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z) - 0.5;
}
