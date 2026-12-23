#pragma once

namespace odl::formats {

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;

    bool operator==(const Vec3&) const = default;
};

} // namespace odl::formats
