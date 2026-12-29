// The scene's look (pce/look.h): Paper Cut's Remaster parts and its soft light, the time of day, then the glasses. The colours are those that are shown, with the sRGB
// curve; row 0 of the picture is the bottom one.
#version 450
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(set = 0, binding = 1) uniform sampler2D sceneDepth;
layout(set = 0, binding = 2, rgb10_a2) uniform writeonly image2D result;
layout(set = 0, binding = 3, std140) uniform Data {
    vec4 inverse[4];
    vec4 eye;      // w: how far the camera's target is
    vec4 forward;
    vec4 light;    // w: the share of the whole look
    vec4 shadow;   // w: how strong the colours are
    vec4 lift;     // w: haze
    vec4 glow;     // w: amount
    vec4 sky;      // w: amount
    vec4 misc;     // how much lamps keep their colour, stars, the share of what is near
    ivec4 size;    // width, height, the number of glasses, whether it is a forest
    vec4 glasses[64 * 3];
    vec4 onto[4];
    vec4 corners;
    vec4 rim;
    vec4 rimColor;
    vec4 blur;
    vec4 grade;
    vec4 darkTint;
    vec4 lightTint;
    vec4 toLamp;
    vec4 soft;
    vec4 softSteps;
};

float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
bool IsEmpty(float depth) { return depth >= 0.99999; }
float DepthAt(ivec2 at) { return texelFetch(sceneDepth, at, 0).r; }

/** The place in the world that a texel shows. */
vec3 WorldAt(vec2 at, float depth) {
    vec2 screen = at / vec2(size.xy) * 2.0 - 1.0;
    vec4 place = inverse[0] * screen.x + inverse[1] * screen.y + inverse[2] * depth + inverse[3];
    return place.xyz / place.w;
}

/** 0: near, 1: the sky and the scenery far behind what the camera looks at. */
float Farness(vec2 at, float depth) {
    if (IsEmpty(depth)) {
        return 1.0;
    }
    float away = dot(WorldAt(at, depth) - eye.xyz, forward.xyz);
    return smoothstep(eye.w * 1.35, eye.w * 2.3, away);
}

/**
 * How much a colour is that of an open sky: blue is its strongest part, it is no grey (clouds) and it is bright (hills are
 * darker).
 */
float SkyColour(vec3 c) {
    float most = max(c.r, max(c.g, c.b)), least = min(c.r, min(c.g, c.b));
    float strength = (most - least) / max(most, 1e-3);
    return smoothstep(0.08, 0.14, c.b - c.r) * smoothstep(-0.09, -0.04, c.b - c.g) * smoothstep(0.18, 0.26, strength) *
           smoothstep(0.47, 0.53, c.b);
}

/**
 * Whether a star may stand here: the open sky, here and all around, so that none lands on a cloud or on the edge of a roof.
 * A far surface that lies flat is water and not the sky.
 */
float OpenSky(ivec2 at, vec3 c) {
    float depth = DepthAt(at);
    float open = Farness(vec2(at) + 0.5, depth) * SkyColour(c);
    if (open <= 0.0) {
        return 0.0;
    }
    float unit = float(size.y) / 480.0;
    ivec2 last = size.xy - 1;
    if (!IsEmpty(depth)) {
        int step_ = int(round(4.0 * unit));
        ivec2 beside = clamp(at + ivec2(step_, 0), ivec2(0), last), above = clamp(at + ivec2(0, step_), ivec2(0), last);
        float besideDepth = DepthAt(beside), aboveDepth = DepthAt(above);
        if (!IsEmpty(besideDepth) && !IsEmpty(aboveDepth) && beside.x != at.x && above.y != at.y) {
            vec3 here = WorldAt(vec2(at) + 0.5, depth);
            vec3 normal = cross(WorldAt(vec2(beside) + 0.5, besideDepth) - here, WorldAt(vec2(above) + 0.5, aboveDepth) - here);
            normal *= dot(normal, here - eye.xyz) > 0.0 ? -1.0 : 1.0;
            open *= 1.0 - smoothstep(0.5, 0.7, normalize(normal + vec3(0.0, 0.0, 1e-9)).y);
        }
    }
    for (int i = 0; i < 16; i++) {
        float ring = i >= 8 ? 8.0 : 3.0;
        float turn = float(i) * 0.7853982 + (i >= 8 ? 0.3926991 : 0.0);
        ivec2 there = clamp(at + ivec2(round(vec2(cos(turn), sin(turn)) * ring * unit)), ivec2(0), last);
        vec3 colour = texelFetch(picture, there, 0).rgb;
        vec3 apart = abs(colour - c);
        open = min(open, Farness(vec2(there) + 0.5, DepthAt(there)) * SkyColour(colour) *
                             (1.0 - smoothstep(0.1, 0.2, max(apart.r, max(apart.g, apart.b)))));
    }
    return open;
}

vec2 Hash(vec2 p) {
    return fract(sin(vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)))) * 43758.5453);
}

/** How far in front of the eye a texel is; the sky a long way. */
float AwayAt(ivec2 at) {
    float depth = DepthAt(at);
    return IsEmpty(depth) ? 1.0e6 : dot(WorldAt(vec2(at) + 0.5, depth) - eye.xyz, forward.xyz);
}

/** The place on the picture of a point of the world; z below 0: behind the eye. */
vec3 ScreenAt(vec3 world) {
    vec4 place = onto[0] * world.x + onto[1] * world.y + onto[2] * world.z + onto[3];
    if (place.w <= 1e-4) {
        return vec3(0.0, 0.0, -1.0);
    }
    return vec3((place.xy / place.w * 0.5 + 0.5) * vec2(size.xy), 1.0);
}

bool IsOnPicture(vec3 place) {
    return place.z > 0.0 && all(greaterThanEqual(place.xy, vec2(0.0))) && all(lessThan(place.xy, vec2(size.xy)));
}

ivec2 Within(vec2 at) { return ivec2(clamp(at, vec2(0.0), vec2(size.xy - 1))); }

/** Noise that a neighbouring texel has another value of, always the same for one place on the screen. */
float Grain(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

/** How blurred what is `away` is: 0 within an eighth of the sharp distance, 1 the most. */
float Blurred(float away) { return clamp((abs(1.0 - blur.y / max(away, 1.0)) - 0.12) * 1.6, 0.0, 1.0); }

/** The surface at a texel: its way outwards, from the nearer of its neighbours at each side. False: it has none. */
bool NormalAt(ivec2 at, vec3 here, out vec3 normal) {
    vec2 middle = vec2(at) + 0.5;
    vec3 right = WorldAt(middle + vec2(1.0, 0.0), DepthAt(Within(vec2(at) + vec2(1.0, 0.0)))) - here;
    vec3 left = here - WorldAt(middle - vec2(1.0, 0.0), DepthAt(Within(vec2(at) - vec2(1.0, 0.0))));
    vec3 above = WorldAt(middle + vec2(0.0, 1.0), DepthAt(Within(vec2(at) + vec2(0.0, 1.0)))) - here;
    vec3 below = here - WorldAt(middle - vec2(0.0, 1.0), DepthAt(Within(vec2(at) - vec2(0.0, 1.0))));
    vec3 across = abs(dot(left, forward.xyz)) < abs(dot(right, forward.xyz)) ? left : right;
    vec3 up = abs(dot(below, forward.xyz)) < abs(dot(above, forward.xyz)) ? below : above;
    normal = cross(across, up);
    if (dot(normal, normal) < 1e-12) {
        return false;
    }
    normal = normalize(normal);
    normal *= dot(normal, eye.xyz - here) < 0.0 ? -1.0 : 1.0;
    return true;
}

/**
 * Goes along a ray until something on the picture stands before it, not further than things are thick. Returns the share of
 * the way, or below 0 when nothing does.
 */
float March(vec3 from, vec3 way, int steps, float start, out ivec2 found) {
    found = ivec2(0);
    for (int i = 0; i < steps; i++) {
        float share = (float(i) + start) / float(steps);
        vec3 point = from + way * share;
        vec3 place = ScreenAt(point);
        if (!IsOnPicture(place)) {
            return -1.0;
        }
        ivec2 there = ivec2(place.xy);
        float gap = dot(point - eye.xyz, forward.xyz) - AwayAt(there);
        if (gap > 0.0 && gap < soft.w) {
            found = there;
            return share;
        }
    }
    return -1.0;
}

/** Paper Cut's Remaster and its soft light; each part is left out while it is off. */
vec3 Remaster(ivec2 at, vec3 c) {
    vec2 middle = vec2(at) + 0.5;
    float unit = float(size.y) / 480.0;  // a pixel of the sizes that the amounts are given in
    float grain = Grain(middle), grain2 = Grain(middle + vec2(37.0, 17.0));
    float depth = DepthAt(at);
    bool isFar = IsEmpty(depth);
    vec3 here = WorldAt(middle, depth);
    float away = isFar ? 1.0e6 : dot(here - eye.xyz, forward.xyz);

    // Out of focus: a disc of texels, each only as far as its own blur reaches, so that what is sharp never spreads.
    if (blur.x > 0.0) {
        float radius = Blurred(away) * blur.x * unit;
        if (radius > 0.75) {
            const int TAPS = 20;
            vec3 sum = c;
            float weights = 1.0;
            for (int i = 0; i < TAPS; i++) {
                float turn = 2.3999632 * float(i) + 6.2831853 * grain;
                vec2 apart = vec2(cos(turn), sin(turn)) * (sqrt((float(i) + 0.5) / float(TAPS)) * radius);
                ivec2 there = Within(middle + apart);
                float weight = clamp(Blurred(AwayAt(there)) * blur.x * unit - length(apart) + 1.0, 0.0, 1.0);
                sum += texelFetch(picture, there, 0).rgb * weight;
                weights += weight;
            }
            c = sum / weights;
        }
    }

    vec3 normal;
    if ((corners.x > 0.0 || soft.x > 0.0) && !isFar && NormalAt(at, here, normal)) {
        vec3 side = normalize(cross(abs(normal.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), normal));
        vec3 other = cross(normal, side);

        // The soft light: what the rays hit takes light away, and gives some of its own colour back.
        if (soft.x > 0.0) {
            vec3 from = here + normal * (0.03 * soft.y + 0.002 * away), bounce = vec3(0.0);
            float hidden = 0.0, shadowed = 0.0;
            int rays = int(softSteps.x);
            ivec2 found;
            for (int i = 0; i < rays; i++) {
                float share = (float(i) + grain) / float(rays), turn = 6.2831853 * (float(i) * 0.618034 + grain2);
                vec3 way = (side * cos(turn) + other * sin(turn)) * sqrt(share) + normal * sqrt(max(1.0 - share, 0.0));
                float hit = March(from, way * soft.y, int(softSteps.y), grain, found);
                if (hit >= 0.0) {
                    hidden += 1.0 - hit;
                    bounce += soft.z > 0.0 ? texelFetch(picture, found, 0).rgb * (1.0 - hit) : vec3(0.0);
                }
            }
            float facing = dot(normal, toLamp.xyz);
            if (toLamp.w > 0.0 && facing > 0.05) {
                float hit = March(from, toLamp.xyz * softSteps.w, int(softSteps.z), grain, found);
                shadowed = hit >= 0.0 ? (1.0 - hit * 0.6) * smoothstep(0.05, 0.3, facing) : 0.0;
            }
            vec3 lit = c;
            c = lit * (1.0 - soft.x * hidden / float(rays)) * (1.0 - toLamp.w * shadowed) + lit * bounce * (soft.z / float(rays));
        }

        // The shade where things meet, towards an ink's colour as on paper and not grey.
        if (corners.x > 0.0) {
            const int RAYS = 24;
            // (off the surface, and no ray along it: flat paper would shade itself with a pattern of dots)
            vec3 from = here + normal * (0.07 * corners.y + 0.002 * away);
            float hidden = 0.0;
            for (int i = 0; i < RAYS; i++) {
                float share = 0.9 * (float(i) + grain) / float(RAYS), turn = 6.2831853 * (float(i) * 0.618034 + grain2);
                vec3 way = (side * cos(turn) + other * sin(turn)) * sqrt(share) + normal * sqrt(max(1.0 - share, 0.0));
                vec3 point = from + way * (corners.y * mix(0.2, 1.0, fract(float(i) * 0.7548777 + grain)));
                vec3 place = ScreenAt(point);
                if (place.z <= 0.0) {
                    continue;
                }
                float there = AwayAt(Within(place.xy));
                // Little by little, or neighbours that hit and miss would show as dots. Only what is near: something far in front
                // never shades.
                float behind = dot(point - eye.xyz, forward.xyz) - there;
                hidden += smoothstep(0.02 * corners.y, 0.35 * corners.y, behind) * clamp(corners.y / max(abs(there - away), 1e-3) - 0.25, 0.0, 1.0);
            }
            c *= mix(vec3(1.0), vec3(0.40, 0.35, 0.33), clamp(1.25 * hidden / float(RAYS) * corners.x, 0.0, 1.0));
        }
    }

    // The edge light: where something near ends before something far, at the lamp's side.
    if (rim.x > 0.0 && !isFar && away < rimColor.w) {
        float least = max(1.0, 0.06 * away), edge = 0.0;
        for (int i = 0; i < 8; i++) {
            float turn = 0.7853982 * float(i);
            vec2 way = vec2(cos(turn), sin(turn));
            float gap = AwayAt(Within(middle + way * (rim.w * unit))) - away;
            edge = max(edge, smoothstep(least, least * 3.0, gap) * (0.3 + 0.7 * max(dot(way, rim.yz), 0.0)));
        }
        c += rimColor.rgb * (edge * rim.x * (1.0 - smoothstep(rimColor.w * 0.6, rimColor.w, away)));
    }

    // The area's colours: its tints by brightness, then how strong the colours are and a gentle curve.
    if (grade.x > 0.0) {
        vec3 g = clamp(c * mix(darkTint.rgb, lightTint.rgb, smoothstep(0.15, 0.75, Luma(c))), 0.0, 1.0);
        g = clamp(mix(vec3(Luma(g)), g, grade.y), 0.0, 1.0);
        g = mix(g, g * g * (3.0 - 2.0 * g), grade.z);
        c = mix(c, g, grade.x);
    }
    return clamp(c, 0.0, 1.0);
}

vec3 TimeOfDay(ivec2 at, vec3 c) {
    vec2 middle = vec2(at) + 0.5;
    float brightness = Luma(c);
    float farness = Farness(middle, DepthAt(at));
    float down = 1.0 - middle.y / float(size.y);  // 0 at the top of the picture

    // The sun's colour, the tint of the dark parts, and how strong the colours are.
    vec3 g = c * light.rgb;
    g *= mix(shadow.rgb, vec3(1.0), smoothstep(0.04, 0.55, brightness));
    g = max(mix(vec3(Luma(g)), g, shadow.w), vec3(0.0));
    g += lift.rgb * (1.0 - smoothstep(0.0, 0.45, Luma(g)));

    // The sky: the far layer's soft blue and its clouds, told by their colour, in the upper part of the picture.
    float most = max(c.r, max(c.g, c.b)), least = min(c.r, min(c.g, c.b));
    float strength = (most - least) / max(most, 1e-3);
    float blue = smoothstep(0.02, 0.15, c.b - max(c.r, c.g) * 0.85) * smoothstep(0.38, 0.5, brightness) * smoothstep(0.18, 0.3, c.r);
    // (all of a far cloud counts, its grey foot too: within the slope its picture's compression would show as blocks)
    float pale = 1.0 - smoothstep(0.1, 0.25, strength);
    float cloud = pale * (size.w != 0 ? smoothstep(0.72, 0.9, brightness) : smoothstep(0.45, 0.7, brightness));
    float skyShare = farness * max(blue, cloud) * (1.0 - smoothstep(0.5, 0.75, down));
    if (size.w != 0) {
        // Between the trees the sky has no layer of its own: any blue and the white glow are it.
        float deep = smoothstep(0.08, 0.25, c.b - max(c.r, c.g) * 0.9) * smoothstep(0.12, 0.25, c.b);
        skyShare = max(max(blue, deep), cloud * 0.6) * (1.0 - smoothstep(0.6, 0.85, down));
        farness = max(farness, skyShare);
        farness *= 1.0 - smoothstep(0.65, 0.85, c.r) * smoothstep(0.5, 0.65, c.g) * smoothstep(0.25, 0.45, c.r - c.b);
    }
    g = mix(g, sky.rgb * (0.55 + 0.9 * brightness), sky.w * skyShare);
    // The hills go towards the sky's colour; water keeps its own.
    float water = smoothstep(0.45, 0.65, strength) * smoothstep(0.05, 0.2, c.b - max(c.r, c.g));
    g = mix(g, sky.rgb * (0.7 + 0.6 * brightness) + g * 0.35, lift.w * farness * (1.0 - skyShare) * 0.6 * (1.0 - 0.85 * water));
    // The low sun behind them.
    vec3 sun = glow.rgb * (glow.w * farness * mix(0.45, 1.0, smoothstep(0.0, 0.6, down)) *
                           mix(1.0, 0.8 * smoothstep(0.25, 0.85, brightness), water));
    g = 1.0 - (1.0 - g) * (1.0 - clamp(sun, 0.0, 1.0));

    // The stars stand still in the world while the camera moves.
    if (misc.y > 0.0) {
        const float CELL = 0.035;
        vec3 way = normalize(WorldAt(middle, 0.5) - eye.xyz);
        float around = atan(way.x, way.z), up = asin(clamp(way.y, -1.0, 1.0));
        vec2 cell = floor(vec2(around, up) / CELL);
        vec2 chance = Hash(cell);
        if (chance.x > 0.55) {
            vec2 star = (cell + 0.2 + 0.6 * Hash(cell + vec2(17.0, 5.0))) * CELL;
            float texel = length(normalize(WorldAt(middle + vec2(1.0, 0.0), 0.5) - eye.xyz) - way) * (float(size.y) / 480.0);
            float radius = max(texel * 1.4, 1e-5);
            float away = length(vec2((around - star.x) * cos(up), up - star.y));
            if (away < radius) {
                float open = OpenSky(at, texelFetch(picture, at, 0).rgb) * (1.0 - smoothstep(0.5, 0.75, down));
                g += vec3(0.86, 0.9, 1.0) * ((1.0 - smoothstep(radius * 0.35, radius, away)) * (0.35 + 0.65 * chance.y * chance.y) *
                                             misc.y * open);
            }
        }
    }

    // Lamps, bright and yellow or orange, keep their light.
    float warm = smoothstep(0.35, 0.6, c.g / max(c.r, 1e-3)) * (1.0 - smoothstep(0.7, 0.95, c.b / max(c.g, 1e-3))) * step(c.b, c.r);
    g = mix(g, c, misc.x * smoothstep(0.86, 0.98, most) * smoothstep(0.35, 0.6, strength) * warm);

    return clamp(mix(c, g, light.w * mix(farness, 1.0, misc.z)), 0.0, 1.0);
}

/**
 * The glasses at a place on their box, from -1 to 1: two rounded lenses hanging on a bar, with a glint. Returns the colour
 * and how much of the picture it covers.
 */
vec4 GlassesAt(vec2 p) {
    float side = abs(p.x);
    vec2 lens = vec2((side - 0.54) / 0.44, p.y);
    // Round below, straight above.
    float shape = p.y > 0.0 ? max(abs(lens.x), p.y) : pow(pow(abs(lens.x), 2.6) + pow(abs(p.y), 2.6), 1.0 / 2.6);
    bool isLens = shape < 1.0;
    bool isBar = p.y > 0.55 && p.y < 1.0 && side < 1.0;
    if (!isLens && !isBar) {
        return vec4(0.0);
    }
    vec3 colour = vec3(0.035, 0.035, 0.05);
    float slant = lens.x + p.y * 0.8;
    if (isLens && shape < 0.86 && slant > -0.45 && slant < -0.05) {
        colour = vec3(0.42, 0.45, 0.55);
    }
    return vec4(colour, isLens && shape < 0.86 ? 0.94 : 1.0);
}

vec3 AddGlasses(ivec2 at, vec3 c) {
    vec2 middle = vec2(at) + 0.5;
    vec3 start = WorldAt(middle, 0.0);
    vec3 way = normalize(WorldAt(middle, 1.0) - start);
    float depth = DepthAt(at);
    float seen = IsEmpty(depth) ? 1e9 : dot(WorldAt(middle, depth) - start, way);
    float nearest = 1e9;
    vec4 found = vec4(0.0);
    for (int i = 0; i < size.z; i++) {
        vec3 right = glasses[i * 3 + 1].xyz, up = glasses[i * 3 + 2].xyz;
        float width = length(right);
        // A little nearer than the eyes they are before.
        vec3 center = glasses[i * 3].xyz - way * (0.3 * width);
        vec3 normal = cross(right, up);
        float slope = dot(normal, way);
        if (abs(slope) < 1e-6 * dot(normal, normal)) {
            continue;
        }
        float away = dot(center - start, normal) / slope;
        if (away <= 0.0 || away > seen || away > nearest) {
            continue;
        }
        vec3 on = start + way * away - center;
        vec2 p = vec2(dot(on, right) / dot(right, right), dot(on, up) / dot(up, up));
        if (abs(p.x) >= 1.0 || abs(p.y) >= 1.0) {
            continue;
        }
        vec4 colour = GlassesAt(p);
        if (colour.a > 0.0) {
            nearest = away;
            found = colour;
        }
    }
    return mix(c, found.rgb, found.a);
}

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(at, textureSize(picture, 0)))) {
        return;
    }
    vec4 color = texelFetch(picture, at, 0);
    if (all(lessThan(at, min(size.xy, textureSize(sceneDepth, 0))))) {
        if (corners.x + soft.x + rim.x + blur.x + grade.x > 0.0) {
            color.rgb = Remaster(at, color.rgb);
        }
        if (light.w > 0.0) {
            color.rgb = TimeOfDay(at, color.rgb);
        }
        if (size.z > 0) {
            color.rgb = AddGlasses(at, color.rgb);
        }
    }
    imageStore(result, at, color);
}
