const int TEETH_REGION = 0, ARMS_REGION = 1, MAINSPRING_REGION = 2, PINION_REGION = 3;
const float ADDENDUM = 1.30, DEDENDUM = 1.57, TOOTH_WIDTH = 1.57;
const float RIM = 0.845, HUB = 0.19, BARREL_WALL = 1.235;

struct Wheel {
    vec2 center;
    float pitch_radius;
    float module_size;
    float arms;
    float leaf_width;
    float brightness;
    float shadow_softness;
    int region;
};
