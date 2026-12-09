#include "world/climbing.h"

namespace garfield::world {

std::vector<ClimbPost> findClimbPosts(const Level& level) {
    std::vector<ClimbPost> posts;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        if (placement.type != "AI_CLIMBPOST") {
            continue;
        }
        const Box box = level.instanceLocalBounds(i);
        const core::Vec3 axis = level.instancePoint(i, {box.center.x, 0.0F, box.center.z});
        const float bottom = level.instancePoint(i, {box.center.x, box.center.y - box.halfExtent.y, box.center.z}).y;
        const float top = level.instancePoint(i, {box.center.x, box.center.y + box.halfExtent.y, box.center.z}).y;
        posts.push_back({std::string(placement.name), level.descriptor().id, axis, bottom, top});
    }
    return posts;
}

}  // namespace garfield::world
