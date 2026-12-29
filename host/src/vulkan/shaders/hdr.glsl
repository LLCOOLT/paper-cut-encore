// The finished picture for a display that shows high dynamic range (finish.h).
#version 450
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D picture;
layout(set = 0, binding = 1) uniform sampler2D unused;
layout(set = 0, binding = 2, rgba16f) uniform writeonly image2D result;
layout(push_constant) uniform Value {
    ivec4 crop;   // x, y, width, height
    float white;  // nits
    float boost;  // how much brighter the brightest gets, 0.5: by half
    int isPq;     // 0: linear, 1.0 is 80 nits; 1: HDR10
};

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(at, crop.zw))) {
        return;
    }
    vec3 color = clamp(texelFetch(picture, at + crop.xy, 0).rgb, 0.0, 1.0);
    float brightest = max(color.r, max(color.g, color.b));
    // The curve of sRGB taken off.
    vec3 nits = mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), greaterThan(color, vec3(0.04045)));
    nits *= white * (1.0 + boost * smoothstep(0.85, 1.0, brightest));
    if (isPq == 0) {
        imageStore(result, at, vec4(nits / 80.0, 1.0));
        return;
    }
    // From the primaries of BT.709 to those of BT.2020 (ITU-R BT.2087), then the curve of SMPTE ST 2084.
    nits = vec3(dot(vec3(0.6274, 0.3293, 0.0433), nits), dot(vec3(0.0691, 0.9195, 0.0114), nits), dot(vec3(0.0164, 0.0880, 0.8956), nits));
    vec3 power = pow(clamp(nits / 10000.0, 0.0, 1.0), vec3(0.1593017578125));
    imageStore(result, at, vec4(pow((0.8359375 + 18.8515625 * power) / (1.0 + 18.6875 * power), vec3(78.84375)), 1.0));
}
