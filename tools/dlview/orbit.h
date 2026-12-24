#pragma once

#include "engine/model/drawable.h"
#include "engine/render/model_renderer.h"

struct Orbit {
    float yaw = 0.5F;   // radians about the world's Y, from the side the models face
    float pitch = 0.3F; // radians above the horizon
    float zoom = 1.0F;  // above 1 the model is nearer
    bool lit = true;

    // The view of a frame that is `aspect` times as wide as it is high.
    odl::render::View view(float aspect) const;
    // Circles the model that `drawable` holds, where `posture` has it.
    void frame(const odl::model::Drawable& drawable, const odl::model::Posture& posture);
    // Circles that much more around the same middle.
    void widen(float times) { radius_ *= times; }
    // Of the ball that is circled.
    float radius() const { return radius_; }

private:
    glm::vec3 centre_{0.0F};
    float radius_ = 1.0F;
};
