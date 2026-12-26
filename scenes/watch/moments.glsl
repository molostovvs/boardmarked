float angle_of_arbor(int arbor, float beats) { return phase(arbor) + turned(arbor, train_beats(beats)); }

float beats_before(float frames) { return beats_now() - frames * beats_in_a_frame(); }

const int ESCAPE_WHEEL = 0;
