#pragma once
// nn::fs results. The game tests only PathNotFound and PathAlreadyExists (fs_File.h); the other numbers follow
// public homebrew documentation and only have to be failures.

#include <string.h>

#include "nn/nn_Result.h"

namespace pce {
namespace fs {

enum Error {
    Error_None = 0,
    Error_PathNotFound = 1,
    Error_PathAlreadyExists = 2,
    Error_TargetLocked = 7,
    Error_NotEnoughSpace = 30,
    Error_MountNameAlreadyExists = 60,
    Error_OutOfRange = 3005,
    Error_DataCorrupted = 4000,
    Error_Unexpected = 5000,
    Error_InvalidArgument = 6001,
    Error_InvalidPath = 6002,
    Error_NotAppendable = 6201,
    Error_ReadNotPermitted = 6202,
    Error_WriteNotPermitted = 6203,
};

inline nn::Result MakeResult(Error error) {
    const unsigned value = error == Error_None ? 0u : 2u | static_cast<unsigned>(error) << 9;
    nn::Result result;
    static_assert(sizeof(result) == sizeof(value), "nn::Result is one word");
    memcpy(&result, &value, sizeof(value));
    return result;
}

}  // namespace fs
}  // namespace pce
