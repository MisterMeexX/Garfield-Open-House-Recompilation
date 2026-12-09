#include "cast.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <numbers>

#include "world/script_objects.h"

namespace garfield::platform {
namespace {

// Marke über dem nächsten Tor des Wettrennens: eine kopfstehende Pyramide (eigene Geometrie).
void addGateMarker(render::TriangleList& list, core::Vec3 gate, float seconds) {
    const float bob = 150.0F * std::sin(seconds * 4.0F);
    const core::Vec3 tip = gate + core::Vec3{0.0F, 1300.0F + bob, 0.0F};
    const float turn = seconds * 1.5F;
    std::array<core::Vec3, 4> base;
    for (int i = 0; i < 4; ++i) {
        const float angle = turn + static_cast<float>(i) * std::numbers::pi_v<float> / 2.0F;
        base[static_cast<std::size_t>(i)] = tip + core::Vec3{std::sin(angle) * 320.0F, 600.0F, std::cos(angle) * 320.0F};
    }
    list.batches.push_back({world::kNoTexture, list.vertices.size(), 18});
    const auto triangle = [&list](core::Vec3 a, core::Vec3 b, core::Vec3 c, std::uint32_t color) {
        for (const auto& point : {a, b, c}) {
            list.vertices.push_back({point, color, 0.0F, 0.0F});
        }
    };
    for (std::size_t i = 0; i < 4; ++i) {
        triangle(tip, base[(i + 1) % 4], base[i], i % 2 == 0 ? 0xFF20C0FFU : 0xFF1090E0U);
    }
    triangle(base[0], base[1], base[2], 0xFF60E0FFU);
    triangle(base[0], base[2], base[3], 0xFF60E0FFU);
}

}  // namespace

Cast::Cast(const world::Character& garfield, const world::World& world, const std::filesystem::path& dataDirectory) {
    for (std::size_t i = 0; i < garfield.textureCount(); ++i) {
        textures_.push_back(&garfield.texture(i));
    }
    // Jedes Modell liegt im Archiv der Level, in denen die Figur vorkommt.
    for (const auto& level : world.levels()) {
        const auto archive = dataDirectory / level->descriptor().archive;
        for (const auto& creature : world::findCreatures(*level)) {
            switch (creature.kind) {
            case world::CreatureKind::Spider:
                load(kSpider, world::creatureFile(creature.kind), archive);
                break;
            case world::CreatureKind::Arlene:
                load(kArlene, world::creatureFile(creature.kind), archive);
                break;
            case world::CreatureKind::Nermal:
                load(kNermal, world::creatureFile(creature.kind), archive);
                load(kNermalRunning, "nermal/run.rws", archive);
                break;
            case world::CreatureKind::Odie:
                load(kOdie, world::creatureFile(creature.kind), archive);
                load(kOdieRunning, "ode/run.rws", archive);
                load(kOdieWalking, "ode/walk.rws", archive);
                load(kOdieKicked, "ode/okick.rws", archive);
                break;
            case world::CreatureKind::Clive:
                break;
            }
        }
    }
    report();
}

void Cast::report() const {
    for (const auto& [role, message] : failures_) {
        if (!actors_[role].model) {
            std::fprintf(stderr, "Figur fehlt: %s\n", message.c_str());
        }
    }
}

void Cast::load(Role role, std::string_view file, const std::filesystem::path& archive) {
    Actor& actor = actors_[role];
    if (actor.model) {
        return;
    }
    try {
        const std::array files{file};
        actor.model = world::Character::load(formats::PakArchive::open(archive), files);
        actor.firstTexture = textures_.size();
        for (std::size_t i = 0; i < actor.model->textureCount(); ++i) {
            textures_.push_back(&actor.model->texture(i));
        }
    } catch (const std::exception& error) {
        // Nicht jedes Archiv hat jede Bewegung; erst wenn keines sie hat, ist es ein Fehler.
        failures_.push_back({role, std::string(file) + " (" + archive.filename().string() + "): " + error.what()});
    }
}

void Cast::add(render::TriangleList& list, Role role, core::Vec3 position, float yawDegrees, float seconds) const {
    const Actor& actor = actors_[role];
    if (!actor.model) {
        return;
    }
    const float duration = actor.model->duration(std::size_t{0});
    const float time = duration > 0.0F ? std::fmod(seconds, duration) : 0.0F;
    auto triangles = actor.model->pose(std::size_t{0}, time);
    for (auto& triangle : triangles) {
        if (triangle.textureIndex != world::kNoTexture) {
            triangle.textureIndex += actor.firstTexture;
        }
    }
    render::append(list, render::buildFigure(triangles, core::Transform(yawDegrees, position)));
}

render::TriangleList Cast::frame(render::TriangleList figure, const world::Explorer& explorer, float seconds,
                                 const std::function<bool(int)>& shown) const {
    const auto& race = explorer.race();
    for (const auto& creature : explorer.creatures()) {
        if (!shown(creature.level) || !explorer.present(creature)) {
            continue;
        }
        if (creature.kind == world::CreatureKind::Arlene) {
            add(figure, kArlene, creature.position, creature.yawDegrees, seconds);
        } else if (creature.kind == world::CreatureKind::Nermal && !race) {
            add(figure, kNermal, creature.position, creature.yawDegrees, seconds);
        }
    }
    for (const auto& odie : explorer.odies()) {
        if (race || !shown(odie.creature.level)) {
            continue;
        }
        const Role role = odie.state == world::OdieState::Kicked      ? kOdieKicked
                          : odie.state == world::OdieState::Following ? kOdieRunning
                          : odie.state == world::OdieState::Idle      ? kOdie
                                                                      : kOdieWalking;
        // Die Bewegung beginnt mit dem Zustand: Ruhe und Tritt laufen von vorn, der Rest von der Uhr.
        add(figure, role, odie.creature.position, odie.creature.yawDegrees, seconds);
    }
    for (const auto& spider : explorer.spiders()) {
        if (!spider.gone && shown(spider.creature.level)) {
            add(figure, kSpider, spider.creature.position, spider.creature.yawDegrees, seconds);
        }
    }
    if (race && shown(world::kGardenLevel)) {
        const auto& rivals = race->rivals();
        for (std::size_t i = 0; i < rivals.size(); ++i) {
            const Role role = i == 0 ? kNermalRunning : kOdieRunning;
            add(figure, role, rivals[i].position, rivals[i].yawDegrees,
                race->state() == world::Race::State::Countdown ? 0.0F : seconds);
        }
        addGateMarker(figure, race->gate(race->nextGate()), seconds);
    }
    return figure;
}

}  // namespace garfield::platform
