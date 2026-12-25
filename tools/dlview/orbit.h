#pragma once

#include "engine/model/drawable.h"
#include "engine/render/model_renderer.h"

struct Orbit {
    float yaw = 0.5F;   // radians about the world's Y, from the side the models face
    float pitch = 0.3F; // radians above the horizon
    float zoom = 1.0F;  // above 1 the model is nearer
    bool lit = true;

    // The view for a frame of aspect ratio `aspect`.
    odl::render::View view(float aspect) const;
    // Orbits the bounding sphere of the model that `drawable` holds, in `pose`.
    void frame(const odl::model::Drawable& drawable, const odl::model::Pose& pose);
    // Orbits a sphere `times` as large about the same centre.
    void widen(float times) { radius_ *= times; }
    // Of the bounding sphere that is orbited.
    float radius() const { return radius_; }

private:
    glm::vec3 centre_{0.0F};
    float radius_ = 1.0F;
};
