const int GROUND_PLANE = 0, TERRAIN = 1, GLOW = 2, REFLECTION = 3, TREE = 4, CHURCH_HOUSE = 5, HOUSE = 6, LIGHT = 7, LAMP = 8, WIRES = 9, MIST = 10, BANK = 11;

const int COLUMNS = 256, BACK_TREES = 200, HOUSES = 120, LIGHTS = 240, REFLECTIONS = 60, TREES = 600, SPANS = 5, PIECES_OF_A_SPAN = 13, BANDS = 32;
const int FIRST_COLUMN = 0, FIRST_GLOW = FIRST_COLUMN + COLUMNS, FIRST_REFLECTION = FIRST_GLOW + VILLAGES;
const int FIRST_BACK_TREE = FIRST_REFLECTION + REFLECTIONS, FIRST_CHURCH = FIRST_BACK_TREE + BACK_TREES, FIRST_HOUSE = FIRST_CHURCH + CHURCHES;
const int FIRST_LIGHT = FIRST_HOUSE + HOUSES, FIRST_TREE = FIRST_LIGHT + LIGHTS, FIRST_WIRES = FIRST_TREE + TREES, FIRST_MIST = FIRST_WIRES + SPANS * PIECES_OF_A_SPAN;
const int FIRST_BANK = FIRST_MIST + BANDS, SLOTS = FIRST_BANK + BANDS;

const int WINDOWS = 4;
struct Window { vec2 middle; float half_width; float strength; };

vec4 packed(Window window) { return vec4(window.middle, window.half_width, window.strength); }
Window unpacked(vec4 window) { return Window(window.xy, window.z, window.w); }

bool is_gable_end(float kind) { return kind > 0.58; }

float height_of_eaves(float high, bool gable_end) { return (gable_end ? 0.50 : 0.46) * high; }

struct Air { float far; float fog; float ground; float per_fog_height; };

const float TALLEST_TREE_OF_A_RIDGE = 14.0, SPRITE_GROUND = 0.015, SPRITE_HEIGHT = 0.955;
const float LAMP_POST = 6.0, METERS_BETWEEN_POLES = 60.0, POLE_HEIGHT = 11.0;
const float EMBANKMENT_TOP = -3.9;
const float ROOM_FOR_GLOW = 9.0;

float line_between_poles(int span) {
    float meters = (float(span) + 0.5) * METERS_BETWEEN_POLES;
    return step(0.56, along_track(meters, 1650.0, 120)) * step(forest_at(meters) + village_at(meters, FIELDS), 0.0);
}
