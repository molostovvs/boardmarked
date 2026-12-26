layout(location = 0) out vec2 corner;
layout(location = 1) flat out vec4 light;
layout(location = 2) flat out vec4 shape;

const float NEAREST = 0.50, FARTHEST = 11.0, FALL_SPEED = 0.42, FOCUS = 2.4, BLUR_IN_FRONT = 0.0170, BLUR_BEHIND = 0.0022;

vec3 place_at(float seconds, float z, vec4 slot, vec4 rock, float falls, int life_now, vec4 chance) {
    float tall = 2.35 * z / FOCAL_LENGTH, wide = 2.0 * (aspect() + 0.2) * z / FOCAL_LENGTH;
    float fallen = seconds / LOOP_SECONDS * falls + slot.y - float(life_now);
    float swing = 0.09 * sin(rock.x * TAU * seconds / LOOP_SECONDS + TAU * rock.z) + 0.035 * sin(rock.y * TAU * seconds / LOOP_SECONDS + TAU * rock.w);
    float x = (fract(chance.x + (drift_of_air(seconds) + swing) / wide + 4.0) - 0.5) * wide;
    float y = EYE_HEIGHT + ((0.5 - fallen) * 2.35 - HORIZON) * z / FOCAL_LENGTH + 0.02 * sin(2.0 * rock.x * TAU * seconds / LOOP_SECONDS + TAU * rock.z);
    return vec3(x, y, z);
}

void main() {
    vec4 slot = random(uvec2(gl_InstanceIndex, 977)), rock = random(uvec2(gl_InstanceIndex, 978));
    rock.xy = floor(LOOP_SECONDS * mix(vec2(0.10, 0.27), vec2(0.22, 0.45), rock.xy));
    float z = NEAREST * pow(FARTHEST / NEAREST, pow(1.0 - slot.x, 0.42));
    float falls = floor(LOOP_SECONDS * FALL_SPEED * (0.75 + 0.5 * slot.z) / (2.35 * z / FOCAL_LENGTH));
    int life = int(iTime / LOOP_SECONDS * falls + slot.y);
    vec4 chance = random(uvec2(gl_InstanceIndex + 31337, life % int(falls)));

    float open = 0.002 + 0.7 * max(iTimeDelta - 0.12, 0.0);
    vec2 now = to_screen(place_at(iTime, z, slot, rock, falls, life, chance)), before = to_screen(place_at(iTime - open, z, slot, rock, falls, life, chance));
    vec2 path = now - before;
    if (abs(path.x) > 0.5) path.x = 0.0;
    float pixels = 0.5 * iResolution.y;
    float radius = (0.0038 + 0.0072 * slot.w * slot.w * slot.w) * FOCAL_LENGTH / z;
    float blur = (z < FOCUS ? BLUR_IN_FRONT : BLUR_BEHIND) * abs(1.0 / z - 1.0 / FOCUS) * FOCAL_LENGTH;
    float wanted = sqrt(radius * radius + blur * blur), size = max(wanted, 1.0 / pixels);
    float half_length = size + 0.5 * length(path);
    vec2 along = length(path) > 0.00001 ? normalize(path) : vec2(0.0, 1.0);

    corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 p = 0.5 * (now + before) + along * corner.y * half_length + vec2(-along.y, along.x) * corner.x * size;
    float solid = radius * radius / (wanted * wanted);
    float strength = min(1.0, pow(solid, 0.62) * 1.05) * pow(wanted / size, 2.0) * size / half_length * mix(1.0, 0.75, smoothstep(5.0, FARTHEST, z));
    float turn = TAU * (chance.y + rock.x / LOOP_SECONDS * iTime * 2.0);
    float gray = step(0.45, chance.z);
    vec3 day = mix(vec3(1.0), mix(param_color, vec3(0.80), 0.35), gray);
    float day_strength = strength * mix(0.95, 0.62, gray);
    light = mix(vec4(param_color * vec3(1.0, 1.02, 1.04) * 0.92, 1.0) * strength * 0.82, vec4(day, 1.0) * day_strength, iLight);
    shape = vec4(turn, clamp(blur / wanted, 0.0, 1.0), chance.w, half_length / size);
    gl_Position = vec4(p.x / aspect(), p.y, 0.0, 1.0);
}
