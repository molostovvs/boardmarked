const float LONGEST_STEP = 1.0 / 45.0;
const int MOST_STEPS = 24;
const float BOUNCES_PER_SECOND = 16.0, FLIGHT_SECONDS = 0.09;
const float LEAP = 0.20, DOWNHILL = 0.27, SWING_THAT_LIFTS = 0.19;
const float TREMBLE = 0.014, CREEP = 0.0032;
const float SHARE_OF_RESTLESS_BOUNCES = 0.003, RESTLESS = 9.0;
const float SPRINKLED_AGAIN_PER_SECOND = 0.008;

vec2 bell_curve(vec2 r) { return sqrt(-2.0 * log(r.x + 1e-7)) * vec2(cos(2.0 * PI * r.y), sin(2.0 * PI * r.y)); }

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    ivec2 grain = ivec2(fragCoord);
    uint id = uint(grain.y) * 65536u + uint(grain.x);
    vec2 plate = half_plate();
    if (iFrame == 0) {
        fragColor = vec4((random(uvec2(id, 1u)).xy * 2.0 - 1.0) * plate, 0.0, 0.0);
        return;
    }
    vec4 state = texelFetch(iChannel1, grain, 0);
    vec2 place = state.xy, velocity = state.zw;
    int steps = clamp(int(ceil(iTimeDelta / LONGEST_STEP)), 1, MOST_STEPS);
    float seconds = iTimeDelta / float(steps);
    for (int i = 0; i < steps; i++) {
        vec4 plate_here = texture(iChannel0, place / vec2(aspect(), 1.0) * 0.5 + 0.5);
        float height = plate_here.x, loud = plate_here.w, sounding = min(4.0 * loud, 1.0);
        vec2 slope = plate_here.yz;
        vec2 towards_stillness = -height * slope;
        vec4 r = random(uvec2(id, uint(iFrame) * 32u + uint(i)));
        if (r.x < BOUNCES_PER_SECOND * seconds) {
            float swing = min(abs(height), 1.8) * loud;
            bool lifted = swing > SWING_THAT_LIFTS * (0.35 + 1.3 * r.w);
            vec2 downhill = towards_stillness / (length(towards_stillness) + 1.0);
            float restless = r.w > 1.0 - SHARE_OF_RESTLESS_BOUNCES ? RESTLESS : 1.0;
            velocity += lifted ? LEAP * swing * (bell_curve(r.yz) + DOWNHILL * downhill) : TREMBLE * restless * sounding * bell_curve(r.yz);
        }
        velocity *= exp(-seconds / FLIGHT_SECONDS);
        place += velocity * seconds + towards_stillness * CREEP * sounding * seconds;
        vec2 beyond = step(plate, abs(place));
        velocity *= 1.0 - 2.0 * beyond;
        place = clamp(place, -plate, plate);
    }
    vec4 fresh = random(uvec2(id, uint(iFrame) * 32u + 31u));
    bool plate_is_loud = loudness() > 0.9;
    if (plate_is_loud && fresh.x < SPRINKLED_AGAIN_PER_SECOND * iTimeDelta) place = (fresh.yz * 2.0 - 1.0) * plate;
    fragColor = vec4(place, velocity);
}
