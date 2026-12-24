#include "engine/camera/perspective.h"

#include <algorithm>
#include <cmath>

namespace odl::camera {

float vertical_field_of_view(float zoom, float aspect) {
    return 2.0F * std::atan(zoom / (2.0F * std::max(aspect, 1.0F)));
}

} // namespace odl::camera
