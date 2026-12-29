// What stands behind the picture where the window has another shape (Finisher::Blur): first a tiny copy of the picture, then one
// that is blurred, then that in the size of the window, with the drawing for the sides. The curtains only get that drawing.
#version 450
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D exact;
layout(set = 0, binding = 1) uniform sampler2D drawing;
layout(set = 0, binding = 2, rgba8) uniform writeonly image2D result;
layout(set = 0, binding = 3) uniform sampler2D picture;  // read smoothly
layout(push_constant) uniform Value {
    ivec4 crop;  // of the picture: x, y, width, height
    ivec2 size;  // of the result
    int step;    // 0 shrink, 1 blur, 2 the whole window, 3 the whole window with the picture as it is
    int side;    // the width of the drawing's halves, 0 without one
};

vec3 At(vec2 place) { return clamp(textureLod(picture, (vec2(crop.xy) + place * vec2(crop.zw)) / vec2(textureSize(picture, 0)), 0.0).rgb, 0.0, 1.0); }

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(at, size))) {
        return;
    }
    vec3 color = vec3(0.0);
    if (step == 0) {
        for (int i = 0; i < 64; i++) {
            color += At((vec2(at) + (vec2(i % 8, i / 8) + 0.5) / 8.0) / vec2(size)) / 64.0;
        }
    } else if (step == 1) {
        float sum = 0.0;
        for (int y = -4; y <= 4; y++) {
            for (int x = -4; x <= 4; x++) {
                float weight = exp(-float(x * x + y * y) / 8.0);
                color += texelFetch(exact, clamp(at + ivec2(x, y), ivec2(0), size - 1), 0).rgb * weight;
                sum += weight;
            }
        }
        color /= sum;
    } else {
        // Darker than the picture, so that it is the picture that is looked at. Its row 0 is the bottom one.
        vec2 place = (vec2(at) + 0.5) / vec2(size);
        color = step == 3 ? texelFetch(exact, at, 0).rgb : At(vec2(place.x, 1.0 - place.y)) * 0.55;
        bool isRight = at.x >= size.x - side;
        if (side > 0 && (at.x < side || isRight)) {
            float across = (float(isRight ? at.x - (size.x - side) : at.x) + 0.5) / float(side);
            vec4 over = textureLod(drawing, vec2((clamp(across, 0.0, 1.0) + (isRight ? 1.0 : 0.0)) * 0.5, place.y), 0.0);
            color = color * (1.0 - over.a) + over.rgb;
        }
    }
    imageStore(result, at, vec4(clamp(color, 0.0, 1.0), 1.0));
}
