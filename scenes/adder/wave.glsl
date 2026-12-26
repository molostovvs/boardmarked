const float RISE = 0.22, FALL = 1.6, CREST = 0.9;
const float STEPS_OF_CHANGE = 5.0;

struct Signal { float level; float crest; };

Signal signal_at(float seconds_behind_front, uint waves_with_one) {
    int wave = 0;
    while (seconds_behind_front < 0.0 && wave < 2) {
        seconds_behind_front += SECONDS_OF_ADDITION;
        wave++;
    }
    float now = float((waves_with_one >> wave) & 1u), before = float((waves_with_one >> (wave + 1)) & 1u);
    float arrived = smoothstep(0.0, max(now > before ? RISE : FALL, STEPS_OF_CHANGE * iTimeDelta), seconds_behind_front);
    float crest = max(now - before, 0.0) * arrived * exp(-seconds_behind_front / CREST);
    return Signal(mix(before, now, arrived), crest);
}

float satin_sheen(float slant, float reach) {
    float from_brightest = (slant - mix(0.95, 0.33, reach)) / 0.26;
    return exp(-from_brightest * from_brightest);
}
