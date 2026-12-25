// The skinning matrices of every pose of the frame.
layout(std430, set = 1, binding = 2) readonly buffer SkinMatrices {
    mat4 skin_matrices[];
};
