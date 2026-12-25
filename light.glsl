// The terrain is drawn into the 8-bit output image: light needs 16 bits, high byte in r and low byte in b. The
// decoding is linear, so a filtered fetch gives the filtered light.
const float MAX_LIGHT = 2.0;

vec2 encode_light(float light) {
    float x = clamp(light / MAX_LIGHT, 0.0, 1.0) * 255.0;
    return vec2(floor(x) / 255.0, fract(x));
}

float decode_light(vec4 texel) { return (texel.r + texel.b / 255.0) * MAX_LIGHT; }
