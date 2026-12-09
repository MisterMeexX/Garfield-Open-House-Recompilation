#include "walk_mode.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace garfield::platform {
namespace {

constexpr float kWalkSpeed = 3000.0F;  // Einheiten pro Sekunde
constexpr float kRunSpeed = 6000.0F;
constexpr float kEyeFollowRate = 15.0F;  // wie schnell die Kamera Stufen nachzieht, pro Sekunde
constexpr float kEyeSnap = 600.0F;       // größere Sprünge (Levelwechsel) ohne Glättung
constexpr int kStartLevel = 3;           // Erdgeschoss
constexpr float kFollowDistance = 2400.0F;     // Verfolgerkamera hinter der Figur
constexpr float kMinFollowDistance = 550.0F;   // Mindestabstand zu Garfield
constexpr float kFollowHeight = 750.0F;        // Blickziel über den Füßen
constexpr float kFollowMargin = 180.0F;        // Abstand der Kamera zu Wänden
constexpr float kFollowStep = 80.0F;
constexpr float kFollowPitch = -14.0F;
constexpr float kTurnRate = 12.0F;          // wie schnell sich die Figur dreht, pro Sekunde
// Dreht das Modell so, dass seine Nase in Blickrichtung zeigt.
constexpr float kModelYaw = 0.0F;

float yawOf(core::Vec3 direction) {
    return std::atan2(direction.x, direction.z) * 180.0F / std::numbers::pi_v<float>;
}

}  // namespace

bool WalkMode::enter(render::FlyCamera& camera, const std::vector<int>& levels) {
    active_ = explorer_.placeBelow(camera.position, levels);
    const auto arriveIn = [this](int level) {
        for (const auto& transition : explorer_.transitions()) {
            const core::Vec3 above = transition.arrival + core::Vec3{0.0F, explorer_.settings().height, 0.0F};
            if (transition.to == level && explorer_.place(level, above)) {
                return true;
            }
        }
        return false;
    };
    // Das Erdgeschoss zuerst, wenn es mit zur Auswahl steht.
    if (!active_ && std::ranges::find(levels, kStartLevel) != levels.end()) {
        active_ = arriveIn(kStartLevel);
    }
    for (std::size_t i = 0; !active_ && i < levels.size(); ++i) {
        active_ = arriveIn(levels[i]);
    }
    active_ = active_ || arriveIn(kStartLevel);
    if (active_) {
        attach(camera);
    }
    return active_;
}

void WalkMode::attach(render::FlyCamera& camera) {
    active_ = true;
    eyeHeight_ = explorer_.walker().feet.y;
    facing_ = camera.yawDegrees();
    camera.rotate(0.0F, (thirdPerson_ ? kFollowPitch : 0.0F) - camera.pitchDegrees());
    placeCamera(camera);
}

bool WalkMode::restore(render::FlyCamera& camera, const world::SaveState& state) {
    world::Explorer restored = fresh_;
    if (!restored.restore(state)) {
        return false;
    }
    explorer_ = std::move(restored);
    announced_.assign(explorer_.pickups().size(), false);
    for (std::size_t i = 0; i < announced_.size(); ++i) {
        announced_[i] = explorer_.isTaken(i);
    }
    attach(camera);
    return true;
}

void WalkMode::toggleView(render::FlyCamera& camera) {
    thirdPerson_ = !thirdPerson_;
    if (active_) {
        camera.rotate(0.0F, (thirdPerson_ ? kFollowPitch : 0.0F) - camera.pitchDegrees());
        placeCamera(camera);
    }
}

void WalkMode::placeCamera(render::FlyCamera& camera) const {
    const auto& feet = explorer_.walker().feet;
    const float eye = explorer_.settings().eyeHeight;
    if (!thirdPerson_) {
        camera.position = {feet.x, eyeHeight_ + eye, feet.z};
        return;
    }
    const core::Vec3 target{feet.x, eyeHeight_ + kFollowHeight, feet.z};
    const core::Vec3 back = camera.forward() * -1.0F;
    const core::Vec3 right = camera.right();
    const auto clearRay = [&](core::Vec3 from, core::Vec3 to) {
        return !explorer_.lineBlocked(from, to) &&
               !explorer_.lineBlocked(from, to + right * 90.0F) &&
               !explorer_.lineBlocked(from, to - right * 90.0F) &&
               !explorer_.lineBlocked(from, to + core::Vec3{0.0F, 70.0F, 0.0F});
    };
    const auto maxDist = [&](core::Vec3 origin, core::Vec3 dir) {
        float d = 0.0F;
        while (d + kFollowStep <= kFollowDistance && clearRay(origin, origin + dir * (d + kFollowStep + kFollowMargin))) {
            d += kFollowStep;
        }
        return d;
    };

    float bestDist = maxDist(target, back);
    core::Vec3 bestPos = target + back * bestDist;
    if (bestDist < kMinFollowDistance) {
        // Auf engen Treppen seitlich und leicht nach oben ausweichen, statt in Garfields Rücken zu fahren.
        const std::array<core::Vec3, 4> offsets{
            right * 420.0F + core::Vec3{0.0F, 180.0F, 0.0F},
            right * -420.0F + core::Vec3{0.0F, 180.0F, 0.0F},
            right * 240.0F + core::Vec3{0.0F, 260.0F, 0.0F},
            right * -240.0F + core::Vec3{0.0F, 260.0F, 0.0F},
        };
        for (const auto& off : offsets) {
            const core::Vec3 shifted = target + off;
            if (explorer_.lineBlocked(target, shifted)) {
                continue;
            }
            const float d = maxDist(shifted, back);
            if (d > bestDist) {
                bestDist = d;
                bestPos = shifted + back * d;
            }
        }
    }
    camera.position = bestPos;
}

core::Vec3 WalkMode::ahead(const render::FlyCamera& camera) const {
    const float radians = facing_ * std::numbers::pi_v<float> / 180.0F;
    return thirdPerson_ ? core::Vec3{std::sin(radians), 0.0F, std::cos(radians)} : camera.forward();
}

bool WalkMode::useDrawer(const render::FlyCamera& camera) {
    const bool used = explorer_.useDrawer(ahead(camera));
    if (used) {
        animator_.playDoor();
    }
    return used;
}

std::vector<core::Vec3> WalkMode::movableOffsets(int level) const {
    std::vector<core::Vec3> offsets;
    const auto& movables = explorer_.movables();
    for (std::size_t i = 0; i < movables.copies().size(); ++i) {
        if (movables.copies()[i].level == level) {
            offsets.push_back(movables.offset(i));
        }
    }
    return offsets;
}

std::vector<float> WalkMode::decorAngles(int level, float seconds) const {
    return explorer_.decorAngles(level, seconds);
}

std::vector<core::Vec3> WalkMode::ballOffsets(int level) const {
    std::vector<core::Vec3> offsets;
    const auto& balls = explorer_.balls();
    for (std::size_t i = 0; i < balls.copies().size(); ++i) {
        if (balls.copies()[i].level == level) {
            offsets.push_back(balls.offset(i));
        }
    }
    return offsets;
}

world::DoorAction WalkMode::useDoor(const render::FlyCamera& camera) {
    const auto action = explorer_.useDoor(ahead(camera));
    if (action) {
        animator_.playDoor();
    }
    return action;
}

render::TriangleList WalkMode::figure() const {
    if (!active_ || !thirdPerson_) {
        return {};
    }
    const auto& feet = explorer_.walker().feet;
    return render::buildFigure(character_.pose(animator_.clip(), animator_.time()),
                               core::Transform(facing_ + kModelYaw, {feet.x, feet.y, feet.z}));
}

std::vector<world::DoorPose> WalkMode::doorPoses(int level) const {
    const auto& doors = explorer_.doors();
    std::vector<world::DoorPose> poses;
    for (std::size_t i = 0; i < doors.copies().size(); ++i) {
        if (doors.copies()[i].level == level) {
            poses.push_back(doors.pose(i));
        }
    }
    return poses;
}

std::vector<bool> WalkMode::filledReturns(int level) const {
    std::vector<bool> filled;
    const auto& errands = explorer_.errands();
    for (std::size_t i = 0; i < errands.spots().size(); ++i) {
        if (errands.spots()[i].level == level) {
            filled.push_back(errands.isFilled(i));
        }
    }
    return filled;
}

std::vector<bool> WalkMode::gonePickups(int level) const {
    std::vector<bool> taken;
    for (std::size_t i = 0; i < explorer_.pickups().size(); ++i) {
        if (explorer_.pickups()[i].level == level) {
            taken.push_back(explorer_.isTaken(i) || explorer_.isHidden(i));
        }
    }
    return taken;
}

std::vector<core::Vec3> WalkMode::pickupOffsets(int level) const {
    std::vector<core::Vec3> offsets;
    for (std::size_t i = 0; i < explorer_.pickups().size(); ++i) {
        if (explorer_.pickups()[i].level == level) {
            offsets.push_back(explorer_.pickupOffset(i));
        }
    }
    return offsets;
}

std::size_t WalkMode::pickupCount(world::PickupKind kind) const {
    return static_cast<std::size_t>(std::ranges::count(explorer_.pickups(), kind, &world::Pickup::kind));
}

std::size_t WalkMode::takenCount(world::PickupKind kind) const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < explorer_.pickups().size(); ++i) {
        count += explorer_.pickups()[i].kind == kind && explorer_.isTaken(i) ? 1 : 0;
    }
    return count;
}

std::vector<world::Pickup> WalkMode::newPickups() {
    announced_.resize(explorer_.pickups().size());
    std::vector<world::Pickup> found;
    for (std::size_t i = 0; i < announced_.size(); ++i) {
        if (explorer_.isTaken(i) && !announced_[i]) {
            announced_[i] = true;
            found.push_back(explorer_.pickups()[i]);
        }
    }
    return found;
}

std::vector<int> WalkMode::levelsInSight() const {
    std::vector<int> levels{explorer_.level()};
    for (const auto& transition : explorer_.transitions()) {
        if (transition.from == explorer_.level()) {
            levels.push_back(transition.to);
        }
    }
    return levels;
}

void WalkMode::update(render::FlyCamera& camera, const WalkInput& input, float seconds) {
    if (!active_) {
        return;
    }
    const auto flat = [](core::Vec3 v) {
        const float length = std::hypot(v.x, v.z);
        return length > 0.0F ? core::Vec3{v.x / length, 0.0F, v.z / length} : core::Vec3{};
    };
    core::Vec3 direction = flat(camera.forward()) * input.forward + flat(camera.right()) * input.right;
    if (std::hypot(direction.x, direction.z) > 1.0F) {
        direction = flat(direction);  // schräg nicht schneller
    }
    const core::Vec3 before = explorer_.walker().feet;
    world::FigureState state;
    if (explorer_.climbing()) {
        // Auch A/D drehen um die Stange; nach rechts heißt aus Sicht der Figur gegen den Winkel.
        explorer_.climb(input.forward, -input.right, input.jump, seconds);
        state.climbDirection = input.forward;
    } else {
        explorer_.update(direction * (input.run ? kRunSpeed : kWalkSpeed), input.jump, seconds);
    }
    const core::Vec3 feet = explorer_.walker().feet;
    state.climbing = explorer_.climbing();
    state.grounded = explorer_.walker().grounded;
    // Ein Sprung durch einen Übergang ist keine Geschwindigkeit.
    const float moved = std::hypot(feet.x - before.x, feet.z - before.z);
    state.speed = seconds > 0.0F && moved < kEyeSnap ? moved / seconds : 0.0F;
    animator_.update(state, seconds);

    if (const auto axis = explorer_.postAxis()) {
        facing_ = yawOf(*axis - feet);
    } else if (std::hypot(direction.x, direction.z) > 0.0F) {
        const float difference = std::remainder(yawOf(direction) - facing_, 360.0F);
        facing_ += difference * std::min(1.0F, kTurnRate * seconds);
    }

    const float difference = feet.y - eyeHeight_;
    eyeHeight_ = std::abs(difference) > kEyeSnap
                     ? feet.y
                     : eyeHeight_ + difference * std::min(1.0F, kEyeFollowRate * seconds);
    placeCamera(camera);
}

}  // namespace garfield::platform
