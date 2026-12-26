const vec2 LANTERN = vec2(0.70, 0.42);
const vec2 LANTERN_RADIUS = vec2(0.050, 0.075);
const float HALF_BOAT = 0.082;

vec2 place_on_boat(vec2 p) {
    float t = loop_angle(), rocking = 1.0 / (1.0 + 12.0 * exposure_beyond_normal());
    float roll = rocking * (0.030 * sin(430.0 * t) + 0.018 * sin(281.0 * t + 1.0));
    vec2 boat = vec2(-0.80 + 0.16 * sin(2.0 * t), -0.170);
    vec2 q = (p - boat) / HALF_BOAT - vec2(0.0, 0.012 * rocking * sin(367.0 * t));
    return vec2(q.x + roll * q.y, q.y - roll * q.x);
}

float boat_covers(vec2 q, float softness) {
    float bow = q.x * q.x * q.x * q.x;
    float rim = 0.085 + 0.20 * bow + 0.05 * q.x, keel = -0.10 + 0.17 * bow;
    float hull = min(min(rim - q.y, q.y - keel), 1.0 - abs(q.x));
    float cabin = min(0.30 * (1.0 - length((q - vec2(-0.20, 0.05)) / vec2(0.46, 0.31))), q.y);
    float pole = min(min(0.011 - abs(q.x - LANTERN.x - 0.012), q.y), LANTERN.y + 0.06 - q.y);
    return smoothstep(-softness, softness, max(max(hull, cabin), pole));
}

float lantern_covers(vec2 q, float softness) {
    return smoothstep(-softness, softness, (1.0 - length((q - LANTERN) / LANTERN_RADIUS)) * LANTERN_RADIUS.x);
}

vec3 with_boat(vec3 color, vec2 p, vec2 slope, float pixel) {
    vec2 q = place_on_boat(p);
    if (abs(q.x) > 4.0 || q.y < -8.0 || q.y > 3.0) return color;
    vec3 wood = wash(vec3(0.012, 0.016, 0.020), 0.86), lantern = param_lamps * (1.0 - iLight);
    if (q.y < 0.0) {
        vec2 mirrored = vec2(q.x + 1.5 * slope.x, 6.0 * slope.y - q.y);
        color = mix(color, wood, 0.62 * boat_covers(mirrored, 0.05 + 0.10 * abs(q.y)));
        color = mix(color, param_lamps, 0.55 * iLight * lantern_covers(mirrored, 0.05));
        float across = (mirrored.x - LANTERN.x) / (0.045 + 0.05 * abs(q.y));
        float below_hull = 1.0 - smoothstep(-0.25, -0.10, q.y);
        color += 0.60 * lantern * below_hull * exp(-0.5 * across * across - abs(mirrored.y - LANTERN.y) / 1.3);
    }
    vec2 from_lantern = q - LANTERN;
    float r2 = dot(from_lantern, from_lantern);
    color = mix(color, wood, boat_covers(q, pixel / HALF_BOAT));
    color = mix(color, param_lamps, iLight * lantern_covers(q, pixel / HALF_BOAT));
    return color + lantern * (0.0045 / (r2 + 0.0035) + 0.012 / (r2 + 0.25)) * exp(-0.4 * r2);
}
