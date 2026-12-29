// The last step of a picture: a filter, the page that leaves it and the drawing over it, then the colour matrix (finish.h).
#version 450
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(set = 0, binding = 1) uniform sampler2D drawing;
layout(set = 0, binding = 2, rgba8) uniform writeonly image2D result;
layout(set = 0, binding = 3) uniform sampler2D kept;
layout(push_constant) uniform Value {
    vec4 rows[3];
    ivec4 crop;  // x, y, width, height
    ivec4 pageCrop;
    vec2 stretch;
    int hasDrawing;
    int kind;  // pce::gfx::Filter
    float strength;
    float time;      // seconds
    int page;        // 0 none, 1 pop-up, 2 turned, 3 folded
    float progress;  // of the page, 0 to 1
    vec2 focus;      // of the photo, from the top left
    int photo;       // its look, its frame << 8, its blur << 16 (pce::gfx::PhotoLook); bit 30: smooth edges
};

const float PI = 3.14159265;

vec3 Get(ivec2 at) { return clamp(texelFetch(picture, clamp(at, ivec2(0), crop.zw - 1) + crop.xy, 0).rgb, 0.0, 1.0); }
float Luma(vec3 color) { return dot(color, vec3(0.299, 0.587, 0.114)); }
float Random(vec2 place) { return fract(sin(dot(place, vec2(41.31, 289.17))) * 24634.63); }
float Noise(vec2 place) {
    vec2 cell = floor(place), part = smoothstep(0.0, 1.0, fract(place));
    return mix(mix(Random(cell), Random(cell + vec2(1, 0)), part.x), mix(Random(cell + vec2(0, 1)), Random(cell + vec2(1, 1)), part.x), part.y);
}

/** The picture between its pixels, `at` in pixels from its corner. */
vec3 GetBetween(vec2 at) {
    vec2 place = clamp(at, vec2(0.5), vec2(crop.zw) - 0.5) + vec2(crop.xy);
    return clamp(textureLod(picture, place / vec2(textureSize(picture, 0)), 0.0).rgb, 0.0, 1.0);
}

/** Smooth edges: where the brightness jumps, the mean along the edge. What is even or finely drawn stays as it is. */
vec3 Smoothed(ivec2 at) {
    vec3 middle = Get(at);
    float m = Luma(middle);
    float a = Luma(Get(at + ivec2(-1, -1))), b = Luma(Get(at + ivec2(1, -1)));
    float c = Luma(Get(at + ivec2(-1, 1))), d = Luma(Get(at + ivec2(1, 1)));
    float least = min(m, min(min(a, b), min(c, d))), most = max(m, max(max(a, b), max(c, d)));
    if (most - least < max(0.05, most * 0.125)) {
        return middle;
    }
    vec2 along = vec2((c + d) - (a + b), (a + c) - (b + d));
    float weak = max((a + b + c + d) * 0.03125, 0.0078);
    along = clamp(along / (min(abs(along.x), abs(along.y)) + weak), -8.0, 8.0);
    vec2 here = vec2(at) + 0.5;
    vec3 near = 0.5 * (GetBetween(here - along / 6.0) + GetBetween(here + along / 6.0));
    vec3 far = 0.5 * near + 0.25 * (GetBetween(here - along * 0.5) + GetBetween(here + along * 0.5));
    float light = Luma(far);
    return light < least || light > most ? near : far;  // the far ones have left the edge
}

/** An old television: dark gaps between 270 lines, coloured stripes, darker corners. */
vec3 Television(vec3 color, ivec2 at) {
    float line = (at.y + 0.5) * 270.0 / crop.w;
    color *= 0.74 + 0.36 * pow(abs(sin(line * PI)), 1.2);
    vec3 stripes = vec3(0.94);
    stripes[at.x * 1080 / crop.w % 3] = 1.1;
    vec2 middle = (at + 0.5) / vec2(crop.zw) - 0.5;
    return color * stripes * (1.0 - 0.7 * dot(middle, middle));
}

/** Fibres lying both ways and fine specks; the page gets warmer and its fibres coarser above a strength of 1. */
vec3 Paper(vec3 color, ivec2 at) {
    vec2 place = at * 540.0 / crop.w;
    float fine = Noise(place * vec2(0.09, 0.55)) + Noise(place * vec2(0.55, 0.09) + 37.0) - 1.0;
    float coarse = Noise(place * vec2(0.03, 0.2) + 11.0) + Noise(place * vec2(0.2, 0.03) + 71.0) - 1.0;
    float specks = Random(floor(place * 1.5)) - 0.5;
    float thick = max(strength - 1.0, 0.0);
    float grain = 1.0 + strength * (0.035 * fine + 0.03 * specks - 0.02) + thick * 0.04 * coarse;
    return color * grain * mix(vec3(1.0), vec3(1.02, 1.0, 0.95), min(strength, 1.0) + 0.4 * thick);
}

vec3 Sharpen(vec3 color, ivec2 at) {
    vec3 around = Get(at + ivec2(1, 0)) + Get(at - ivec2(1, 0)) + Get(at + ivec2(0, 1)) + Get(at - ivec2(0, 1));
    return color + 0.6 * (color - 0.25 * around);
}

/** How much the colours change around a place. */
float Edge(ivec2 at, int reach) {
    vec3 across = Get(at + ivec2(reach, 0)) - Get(at - ivec2(reach, 0));
    vec3 along = Get(at + ivec2(0, reach)) - Get(at - ivec2(0, reach));
    return sqrt(dot(across, across) + dot(along, along));
}
/** Ink where the colours change much, and a pale rim beside it, as the edge of thick paper that was cut. */
vec3 CutPaper(vec3 color, ivec2 at) {
    int step = max(crop.w / 720, 1);
    float ink = smoothstep(0.35, 0.7, Edge(at, step));
    float rim = smoothstep(0.35, 0.7, max(Edge(at + ivec2(0, 2 * step), step), Edge(at + ivec2(2 * step, 0), step)));
    color = mix(color, vec3(0.98, 0.96, 0.9), 0.55 * rim * (1.0 - ink));
    return mix(color, vec3(0.12, 0.09, 0.12), 0.8 * ink);
}

/** A sheet folded into four by two panels, each tilted another way, with a light that goes slowly across. */
vec3 Folded(vec3 color, ivec2 at) {
    vec2 place = (at + 0.5) / vec2(crop.zw) * vec2(4.0, 2.0);
    ivec2 panel = ivec2(place);
    vec2 inside = fract(place);
    float tilt = (panel.x + panel.y) % 2 == 0 ? 1.0 : -1.0;
    float light = sin(time * 0.35 + place.x * 0.8);
    color *= 1.0 + 0.07 * tilt * light + 0.05 * tilt * (inside.x - 0.5);
    // The folds, not at the picture's own edges: a dark line with a bright one beside it.
    vec2 size = vec2(crop.zw) / vec2(4.0, 2.0);
    vec2 away = (place - round(place)) * size * 1080.0 / crop.w;
    bvec2 isFold = bvec2(round(place.x) > 0.0 && round(place.x) < 4.0, round(place.y) > 0.0 && round(place.y) < 2.0);
    for (int i = 0; i < 2; i++) {
        if (isFold[i]) {
            color *= 1.0 - 0.16 * exp(-away[i] * away[i] / 6.0) + 0.1 * exp(-(away[i] - 5.0) * (away[i] - 5.0) / 8.0);
        }
    }
    return color;
}

/** The kept picture at a place from its bottom left corner, 0 to 1. */
vec3 PageAt(vec2 place) {
    vec2 at = (vec2(pageCrop.xy) + clamp(place, 0.0, 1.0) * vec2(pageCrop.zw)) / vec2(textureSize(kept, 0));
    return clamp(textureLod(kept, at, 0.0).rgb, 0.0, 1.0);
}

/** The page falls over backwards around its lower edge, seen from the front. */
vec3 PopUp(vec2 place, vec3 color) {
    const float EYE = 1.6;  // how far the eye is away, in heights of the picture
    float angle = progress * PI * 0.5;
    float c = cos(angle), s = sin(angle);
    float along = place.y * EYE / max(EYE * c - place.y * s, 1e-4);
    if (EYE * c - place.y * s <= 0.0 || along > 1.0) {
        return color;
    }
    float across = 0.5 + (place.x - 0.5) * (EYE + along * s) / EYE;
    if (across < 0.0 || across > 1.0) {
        return color;
    }
    return PageAt(vec2(across, along)) * mix(1.0, 0.45, s);
}

/** The page is rolled around an upright stick that moves from right to left. */
vec3 Turned(vec2 place, vec3 color) {
    const float RADIUS = 0.09;
    float stick = mix(1.0, -PI * RADIUS - RADIUS, progress) + place.y * 0.12 * sin(progress * PI);
    float past = place.x - stick;
    if (past > RADIUS) {
        // The new picture, in the roll's shadow close to it.
        float shade = 1.0 - 0.45 * (1.0 - smoothstep(0.0, 0.08, past - RADIUS)) * step(-RADIUS, stick);
        return color * shade;
    }
    // The back of the page, over the stick and on to the left.
    float turn = past > 0.0 ? asin(clamp(past / RADIUS, 0.0, 1.0)) : 0.0;
    float back = past > 0.0 ? stick + RADIUS * (PI - turn) : stick + RADIUS * PI - past;
    if (back <= 1.0) {
        float light = past > 0.0 ? mix(1.0, 0.7, past / RADIUS) : 1.0;
        vec3 through = PageAt(vec2(back, place.y));
        return mix(vec3(0.96, 0.94, 0.88), through, 0.12) * light;
    }
    float front = past > 0.0 ? stick + RADIUS * turn : place.x;
    if (front > 1.0) {
        return color;
    }
    float light = past > 0.0 ? mix(1.0, 0.55, past / RADIUS) : 1.0 - 0.25 * smoothstep(-0.06, 0.0, past);
    return PageAt(vec2(front, place.y)) * light;
}

/** The page is folded together to the left in a zigzag of four parts. */
vec3 FoldedAway(vec2 place, vec3 color) {
    const float PARTS = 4.0;
    float width = 1.0 - progress;
    if (width <= 0.0 || place.x > width) {
        return color;
    }
    float across = place.x / width;
    float part = across * PARTS;
    float in_part = fract(part);
    bool isOdd = mod(floor(part), 2.0) > 0.5;
    // Every other fold is nearer to the eye, so the page is higher there.
    float depth = sqrt(max(1.0 - width * width, 0.0));
    float nearness = (isOdd ? 1.0 - in_part : in_part) * depth;
    float along = 0.5 + (place.y - 0.5) * (1.12 - 0.12 * (nearness + 1.0 - depth));
    if (along < 0.0 || along > 1.0) {
        return color;
    }
    float light = 1.0 - depth * (isOdd ? 0.45 : 0.12);
    return PageAt(vec2(across, along)) * light;
}

/** A photo is sharp around its focus; away from it each pixel is the mean of a wider and wider disc. */
vec3 Blurred(ivec2 at, int blur) {
    vec2 place = (vec2(at) + 0.5) / vec2(crop.zw);
    float radius = blur == 1 ? 0.22 : 0.15;
    vec2 away = (vec2(place.x, 1.0 - place.y) - focus) * vec2(float(crop.z) / crop.w, 0.75);
    float disc = smoothstep(radius, radius * 2.4 + 0.06, length(away)) * (blur == 1 ? 5.0 : 10.0) * crop.w / 480.0;
    if (disc < 0.5) {
        return Get(at);
    }
    vec3 sum = vec3(0.0);
    float turn = Random(vec2(at)) * 2.0 * PI;  // another for each pixel: grain and no rings
    for (int i = 0; i < 32; i++) {
        float angle = float(i) * 2.39996323 + turn;
        sum += Get(at + ivec2(round(vec2(cos(angle), sin(angle)) * sqrt((float(i) + 0.5) / 32.0) * disc)));
    }
    return sum / 32.0;
}

/** Between grey (0) and more than its own colours, with a contrast around the middle grey. */
vec3 Saturated(vec3 color, float colors, float contrast) {
    return (mix(vec3(Luma(color)), color, colors) - 0.5) * contrast + 0.5;
}

/** The colours of a photo and its darker corners. */
vec3 PhotoColors(vec3 color, vec2 place, int look) {
    float corners = 0.0;
    switch (look) {
    case 1:
        color = vec3(dot(color, vec3(0.393, 0.769, 0.189)), dot(color, vec3(0.349, 0.686, 0.168)), dot(color, vec3(0.272, 0.534, 0.131)));
        corners = 0.35;
        break;
    case 2: color = Saturated(color, 0.0, 1.0); break;
    case 3:
        color = Saturated(color, 0.0, 1.45);
        corners = 0.55;
        break;
    case 4: color = Saturated(color, 1.45, 1.08); break;
    case 5:
        color = color * vec3(1.08, 1.02, 0.86) + vec3(0.02, 0.005, 0.0);
        corners = 0.15;
        break;
    case 6: color = color * vec3(0.9, 1.0, 1.1) + vec3(0.0, 0.01, 0.03); break;
    case 7:
        color = Saturated(color, 0.7, 0.8) + vec3(0.07, 0.04, 0.02);
        corners = 0.3;
        break;
    }
    float aspect = float(crop.z) / crop.w;
    float far = length((place - 0.5) * vec2(aspect, 1.0)) / (0.5 * sqrt(aspect * aspect + 1.0));
    return clamp(color, 0.0, 1.0) * (1.0 - corners * smoothstep(0.45, 1.0, far));
}

/** How far a place is outside a box with round corners. */
float FromBox(vec2 place, vec2 halves, float round_) {
    vec2 out_ = abs(place) - halves + round_;
    return length(max(out_, 0.0)) + min(max(out_.x, out_.y), 0.0) - round_;
}

/** The frames, measured in heights of the picture. */
vec3 PhotoFrame(vec3 color, ivec2 at, int frame) {
    vec2 place = (vec2(at) + 0.5) / crop.w;
    float wide = float(crop.z) / crop.w;
    vec2 side = min(place, vec2(wide, 1.0) - place);  // to the nearest edge
    float edge = min(side.x, side.y);
    float grain = Noise(vec2(at) * 480.0 / crop.w * 0.35);
    if (frame == 1) {
        // A paper border with a torn edge, and a little shadow inside it.
        float border = 0.045 + 0.007 * Noise(vec2((side.y < side.x ? place.x : place.y) * 90.0, 3.0));
        return edge < border ? vec3(0.97, 0.95, 0.89) * (0.96 + 0.05 * grain) : color * (0.8 + 0.2 * smoothstep(border, border + 0.014, edge));
    }
    if (frame == 2) {
        // A stamp: holes around a white margin with a red line in it.
        const float GAP = 0.05, MARGIN = 0.065;
        vec2 along = (fract(place / GAP) - 0.5) * GAP;
        if ((side.y < 0.03 && length(vec2(along.x, side.y)) < 0.017) || (side.x < 0.03 && length(vec2(along.y, side.x)) < 0.017)) {
            return vec3(0.16, 0.13, 0.18);
        }
        if (edge < MARGIN) {
            return abs(edge - (MARGIN - 0.016)) < 0.0035 ? vec3(0.7, 0.14, 0.18) : vec3(0.98, 0.97, 0.94) * (0.97 + 0.03 * grain);
        }
        return color;
    }
    if (frame == 3) {
        // A film strip: dark bands above and below with their holes.
        const float BAND = 0.105, PITCH = 0.08;
        if (side.y < BAND) {
            vec2 hole = vec2((fract(place.x / PITCH) - 0.5) * PITCH, side.y - BAND * 0.5);
            return FromBox(hole, vec2(0.018, 0.024), 0.006) < 0.0 ? vec3(0.9, 0.88, 0.82) : vec3(0.06, 0.05, 0.05) * (0.8 + 0.4 * grain);
        }
        return color * (0.88 + 0.12 * smoothstep(BAND, BAND + 0.02, side.y));
    }
    // A storybook's: a plum cover around the page, a line of gold, round corners inside.
    const float COVER = 0.055;
    float outside = FromBox(place - vec2(wide, 1.0) * 0.5, vec2(wide, 1.0) * 0.5 - COVER, 0.05);
    if (outside > 0.0) {
        return outside < 0.007 ? vec3(0.88, 0.7, 0.32) * (0.9 + 0.2 * grain) : vec3(0.27, 0.13, 0.32) * (0.85 + 0.25 * grain);
    }
    return color * (0.82 + 0.18 * smoothstep(0.0, 0.025, -outside));
}

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(at, crop.zw))) {
        return;
    }
    int photoLook = photo & 255, photoFrame = photo >> 8 & 255, photoBlur = photo >> 16 & 255;
    vec3 color = photoBlur != 0 ? Blurred(at, photoBlur) : (photo >> 30 & 1) != 0 ? Smoothed(at) : Get(at);
    switch (kind) {
    case 1: color = Television(color, at); break;
    case 2: color = Paper(color, at); break;
    case 3: color = Sharpen(color, at); break;
    case 4: color = CutPaper(color, at); break;
    case 5: color = Folded(color, at); break;
    }
    color = clamp(color, 0.0, 1.0);
    vec2 place = (vec2(at) + 0.5) / vec2(crop.zw);
    if (photoLook != 0) {
        color = PhotoColors(color, place, photoLook);
    }
    if (photoFrame != 0) {
        color = PhotoFrame(color, at, photoFrame);
    }
    if (page == 1) {
        color = PopUp(place, color);
    } else if (page == 2) {
        color = Turned(place, color);
    } else if (page == 3) {
        color = FoldedAway(place, color);
    }
    if (hasDrawing != 0) {
        // The game's row 0 is the bottom one, the drawing's the top one. It keeps the shape 16:9 in the middle.
        vec2 inside = (place - 0.5) * stretch + 0.5;
        if (all(greaterThanEqual(inside, vec2(0.0))) && all(lessThanEqual(inside, vec2(1.0)))) {
            vec4 over = textureLod(drawing, vec2(inside.x, 1.0 - inside.y), 0.0);
            color = color * (1.0 - over.a) + over.rgb;
        }
    }
    color = vec3(dot(rows[0].rgb, color), dot(rows[1].rgb, color), dot(rows[2].rgb, color));
    imageStore(result, at, vec4(clamp(color, 0.0, 1.0), 1.0));
}
