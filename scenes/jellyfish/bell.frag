layout(location = 0) in vec3 normal;
layout(location = 1) in vec3 around;
layout(location = 2) in vec2 place;
layout(location = 3) flat in vec4 look;
layout(location = 4) flat in float inside;
layout(location = 0) out vec4 density;

const float LOBES = 32.0, RAYS = 16.0;

float soft_step(float distance_, float width) { return clamp(0.5 + distance_ / width, 0.0, 1.0); }

void main() {
    float u = place.x, angle = place.y, clearness = look.x;
    float lobes = 1.035 - 0.055 * pow(abs(cos(0.5 * LOBES * angle)), 6.0);
    float to_margin = lobes - u, u_pixel = max(fwidth(u), 1e-5);
    float cover = soft_step(to_margin, 1.6 * u_pixel);

    float folds = smoothstep(0.50, 0.95, u) * (0.25 + 0.75 * look.y);
    vec3 n = normalize(normalize(normal) + around * 0.42 * folds * sin(LOBES * angle));
    float smooth_facing = normalize(normal).z, facing = abs(n.z);
    float squared = smooth_facing * smooth_facing;
    cover *= smoothstep(0.0, 1.8, squared / max(fwidth(squared), 1e-6));
    float back = smooth_facing < 0.0 ? 1.0 : 0.0;

    float edge = pow(1.0 - facing, 3.0);
    float from_above = 0.5 + 0.5 * n.y;
    float margin_band = exp(-max(to_margin, 0.0) / 0.016) + 0.35 * exp(-max(to_margin, 0.0) / 0.09);

    float ray = abs(fract(angle / TAU * RAYS) - 0.5) * 2.0;
    float opening = 0.12 + 0.42 * smoothstep(0.22, 1.0, u);
    float ray_width = max(0.05, 1.3 * fwidth(ray));
    float vee = smoothstep(ray_width, 0.0, abs(ray - opening)) * smoothstep(0.24, 0.34, u) * (1.0 - smoothstep(0.86, 0.98, u));
    float canal = pow(abs(cos(0.5 * LOBES * angle)), 24.0) * smoothstep(0.3, 0.7, u);

    float organ = exp(-pow(u / 0.42, 4.0)) * (0.5 + 0.5 * cos(4.0 * angle)) * smoothstep(0.06, 0.24, u);
    float sheen = pow(max(dot(n, normalize(vec3(-0.25, 0.85, 0.45))), 0.0), 14.0);

    float glass = (0.045 + 0.62 * edge + 0.17 * margin_band + 0.075 * vee + 0.03 * canal) * (0.35 + 0.95 * from_above) + 0.10 * sheen;
    float warm_glass = inside * (0.16 * organ + 0.05 * exp(-u * u / 0.12));
    glass *= mix(1.0, 0.30, inside);

    vec2 skin = vec2(cos(angle), sin(angle)) * u;
    float blotch = value_noise(skin * 3.2 + look.z * 7.0) * 0.65 + value_noise(skin * 9.0 + look.z * 3.0) * 0.35;
    float pooled = smoothstep(0.35, 0.75, blotch), stroke = smoothstep(ray_width * 1.5, 0.0, ray - opening) * smoothstep(0.24, 0.36, u) * (1.0 - smoothstep(0.80, 0.95, u));
    float wash = 0.07 + 0.20 * pooled * (0.4 + 0.6 * u) + 0.55 * edge + 0.10 * margin_band * (0.4 + blotch) + 0.10 * folds * (0.5 + 0.5 * sin(LOBES * angle));
    wash *= (1.0 - 0.85 * sheen) * mix(1.0, 0.45, inside);
    float rose = (1.0 - inside) * (0.26 * stroke * (0.35 + 0.65 * blotch) + 0.10 * margin_band * blotch) + inside * (0.25 * organ + 0.10 * exp(-u * u / 0.10));

    vec2 pigment = mix(vec2(glass, warm_glass), vec2(wash, rose), iLight) * mix(1.0, 0.5, back);
    density = vec4(pigment, 0.0, 0.0) * cover * clearness;
}
