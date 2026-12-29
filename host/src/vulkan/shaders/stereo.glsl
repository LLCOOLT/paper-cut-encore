// Puts the pictures of the two eyes together (finish.h).
#version 450
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D leftEye;
layout(set = 0, binding = 1) uniform sampler2D rightEye;
layout(set = 0, binding = 2, rgba8) uniform writeonly image2D result;
layout(push_constant) uniform Value {
    ivec4 left;   // x, y, width, height
    ivec4 right;
    ivec2 size;   // of the result
    int kind;     // pce::gfx::Stereo
};

vec3 Left(ivec2 at) { return clamp(texelFetch(leftEye, min(at, left.zw - 1) + left.xy, 0).rgb, 0.0, 1.0); }
vec3 Right(ivec2 at) { return clamp(texelFetch(rightEye, min(at, right.zw - 1) + right.xy, 0).rgb, 0.0, 1.0); }

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(at, size))) {
        return;
    }
    vec3 color;
    if (kind == 1 || kind == 2) {
        bool isRight = at.x >= size.x / 2;
        ivec2 from = ivec2(isRight ? at.x - size.x / 2 : at.x, at.y);
        ivec2 next = ivec2(0);
        if (kind == 2) {
            from.x *= 2;  // the middle of two
            next.x = 1;
        }
        color = isRight ? mix(Right(from), Right(from + next), 0.5) : mix(Left(from), Left(from + next), 0.5);
    } else if (kind == 3 || kind == 4) {
        bool isRight = at.y < size.y / 2;  // row 0 is the bottom one
        ivec2 from = ivec2(at.x, isRight ? at.y : at.y - size.y / 2);
        ivec2 next = ivec2(0);
        if (kind == 4) {
            from.y *= 2;
            next.y = 1;
        }
        color = isRight ? mix(Right(from), Right(from + next), 0.5) : mix(Left(from), Left(from + next), 0.5);
    } else if (kind == 7 || kind == 8) {
        // Two players' views, each with its middle in the middle of its half.
        color = (kind == 7 ? at.x >= size.x / 2 : at.y < size.y / 2) ? Right(at) : Left(at);
    } else if (kind == 10) {
        // The first one alone, smaller, its row 0 at the top.
        vec2 share = vec2(left.zw) / vec2(size), from = (vec2(at.x, size.y - 1 - at.y) + 0.5) * share, apart = share * 0.25;
        color = (Left(ivec2(from - apart)) + Left(ivec2(from + vec2(apart.x, -apart.y))) + Left(ivec2(from + vec2(-apart.x, apart.y))) +
                 Left(ivec2(from + apart))) * 0.25;
    } else {
        vec3 a = Left(at), b = Right(at);
        // Red seen by one eye alone flickers, so the red glass gets the brightness of the other colours.
        color = kind == 5 ? vec3(dot(a, vec3(0.3, 0.5, 0.2)), b.gb) : vec3(b.r, a.g, b.b);
    }
    imageStore(result, at, vec4(color, 1.0));
}
