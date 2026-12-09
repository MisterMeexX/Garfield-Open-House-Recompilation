#include "game/session.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

#include "core/error.h"

namespace garfield::game {
namespace {

using world::PickupKind;
using world::Talk;

constexpr float kMessageSeconds = 4.0F;
constexpr float kOdieSpeechSeconds = 10.0F;  // Sperre der Sprüche beim Treten (0x3977B0)
constexpr int kOdieFirstLine = 219;           // bis 223
constexpr int kOdieLines = 5;
constexpr float kNermalRemarkReach = 2500.0F;
constexpr float kNermalRemarkSeconds = 40.0F;
constexpr float kPushSoundSeconds = 0.3F;  // der Ton (0,22 s) läuft bei jedem Schiebeschritt (0x3725A4)
constexpr std::uint32_t kBoardSeed = 0x5EED;

std::array<JigsawBoard, kJigsawBoards> freshBoards() {
    return {JigsawBoard(0, kBoardSeed), JigsawBoard(1, kBoardSeed + 1), JigsawBoard(2, kBoardSeed + 2)};
}

std::size_t filledCount(const world::Explorer& explorer) { return explorer.errands().done(); }

}  // namespace

Session::Session(world::Explorer fresh) : fresh_(std::move(fresh)), explorer_(fresh_), boards_(freshBoards()) {
    restart();
}

void Session::setJigsawLayout(std::size_t board, std::vector<JigsawPoint> targets) {
    layouts_.at(board) = std::move(targets);
    boards_.at(board).setTargets(layouts_[board]);
}

void Session::applyLayouts() {
    for (std::size_t i = 0; i < boards_.size(); ++i) {
        boards_[i].setTargets(layouts_[i]);
    }
}

void Session::restart() {
    explorer_ = fresh_;
    boards_ = freshBoards();
    applyLayouts();
    speedrun_.start();
    played_ = 0.0F;
    bestImproved_ = false;
    messages_.clear();
    messageSeconds_ = 0.0F;
    spoken_ = -1;
    cues_.clear();
    announced_.assign(explorer_.pickups().size(), false);
    delivered_ = 0;
    announcedLasagna_ = false;
    announcedEverything_ = false;
    announcedTidy_ = false;
    odieSpeech_ = 0.0F;
    nermalRemark_ = 0.0F;
    nermalNear_ = false;
    nermalLine_ = 0;
}

std::size_t Session::boardsSolved() const {
    return static_cast<std::size_t>(std::ranges::count_if(boards_, &JigsawBoard::solved));
}

std::string Session::save() const {
    std::ostringstream out;
    // Eigene Zeilen vor dem Spielstand der Welt.
    out << "played " << played_ << '\n';
    for (std::size_t i = 0; i < boards_.size(); ++i) {
        // Bei einem Brett mit gelegten Teilen: `board <Nummer> <Teil> <Teil> ...`; ein gelöstes steht als `board <Nummer>`
        // allein (so schrieben es frühere Fassungen).
        if (boards_[i].solved()) {
            out << "board " << i << '\n';
        } else if (const auto placed = boards_[i].placedPieces(); !placed.empty()) {
            out << "board " << i;
            for (const int piece : placed) {
                out << ' ' << piece;
            }
            out << '\n';
        }
    }
    out << world::writeSave(explorer_.save());
    return out.str();
}

bool Session::load(std::string_view save) {
    const auto start = save.find("garfield-save");
    if (start == std::string_view::npos) {
        return false;
    }
    float played = 0.0F;
    std::array<bool, kJigsawBoards> solved{};
    std::array<std::vector<int>, kJigsawBoards> partial;
    std::istringstream own{std::string(save.substr(0, start))};
    std::string line;
    while (std::getline(own, line)) {
        std::istringstream fields(line);
        std::string key;
        fields >> key;
        if (key == "played") {
            fields >> played;
        } else if (std::size_t board = 0; key == "board" && fields >> board && board < solved.size()) {
            int piece = 0;
            while (fields >> piece) {
                partial[board].push_back(piece);
            }
            solved[board] = partial[board].empty();
        }
    }
    world::Explorer restored = fresh_;
    try {
        if (!restored.restore(world::parseSave(save.substr(start)))) {
            return false;
        }
    } catch (const core::FormatError&) {
        return false;
    }
    restart();
    explorer_ = std::move(restored);
    played_ = played;
    for (std::size_t i = 0; i < solved.size(); ++i) {
        if (solved[i]) {
            boards_[i].solve();
        } else if (!partial[i].empty()) {
            boards_[i].restore(partial[i]);
        }
    }
    for (std::size_t i = 0; i < announced_.size(); ++i) {
        announced_[i] = explorer_.isTaken(i);
    }
    delivered_ = filledCount(explorer_);
    announcedLasagna_ = lasagnaComplete(explorer_.errands());
    announcedTidy_ = explorer_.errands().total() > 0 && filledCount(explorer_) == explorer_.errands().total();
    speedrun_.invalidate();
    return true;
}

void Session::say(Message message) {
    // Eine neue Äußerung verdrängt, was noch wartet; sonst hinkt der Text dem Geschehen hinterher.
    if (messages_.size() > 3) {
        messages_.pop_back();
    }
    messages_.push_back(message);
    if (messages_.size() == 1) {
        messageSeconds_ = kMessageSeconds;
        spoken_ = message.textId;
    }
}

int Session::takeSpoken() { return std::exchange(spoken_, -1); }

std::vector<Cue> Session::takeCues() { return std::exchange(cues_, {}); }

float Session::timeLeft(const Settings& settings) const {
    const float limit = timerSeconds(settings.timer);
    return limit > 0.0F ? std::max(limit - played_, 0.0F) : 0.0F;
}

bool Session::timeUp(const Settings& settings) const {
    return timerSeconds(settings.timer) > 0.0F && timeLeft(settings) <= 0.0F;
}

void Session::collectEvents() {
    announced_.resize(explorer_.pickups().size());
    for (std::size_t i = 0; i < announced_.size(); ++i) {
        if (!explorer_.isTaken(i) || announced_[i]) {
            continue;
        }
        announced_[i] = true;
        const auto kind = explorer_.pickups()[i].kind;
        cues_.push_back(kind == PickupKind::Key           ? Cue::Key
                        : kind == PickupKind::JigsawPiece ? Cue::Piece
                        : kind == PickupKind::Flower      ? Cue::Flower
                                                          : Cue::Item);
        if (kind == PickupKind::Key) {
            say({-1, Ui::Unlocked});
        }
        if (kind == PickupKind::Parcel) {
            say({604});  // "Na so was! Ein Päckchen ..."
            say({605});  // Nermal: "Hier bin ich, Nermal, die süßeste Katze der Welt ..."
            say({606});
        }
        if (kind == PickupKind::Flower) {
            say({634});  // "Eine der Blumen für Arlene!"
        }
    }
    if (const auto filled = filledCount(explorer_); filled > delivered_) {
        delivered_ = filled;
        cues_.push_back(Cue::Delivered);
    }
    if (!announcedLasagna_ && lasagnaComplete(explorer_.errands())) {
        announcedLasagna_ = true;
        cues_.push_back(Cue::Done);
        say({-1, Ui::Lasagna});
    }
    if (const auto total = explorer_.errands().total(); !announcedTidy_ && total > 0 && delivered_ == total) {
        announcedTidy_ = true;
        cues_.push_back(Cue::Won);
    }
    for (int latches = explorer_.takeDoorLatches(); latches > 0; --latches) {
        cues_.push_back(Cue::DoorLatched);
    }
    for (const auto event : explorer_.takeOdieEvents()) {
        if (event == world::OdieEvent::Kicked) {
            cues_.push_back(Cue::OdieKicked);
            if (odieSpeech_ <= 0.0F) {
                odieSpeech_ = kOdieSpeechSeconds;
                say({kOdieFirstLine + static_cast<int>(odieRandom_++ % kOdieLines)});
            } else {
                cues_.push_back(Cue::OdieYelp);
            }
        } else {
            cues_.push_back(Cue::OdieYelp);
            cues_.push_back(Cue::OdieBump);
        }
    }
    if (explorer_.takeSpiderHit()) {
        cues_.push_back(Cue::Hit);
    }
    if (const auto result = explorer_.takeRaceResult()) {
        const bool won = *result == world::Race::State::Won;
        cues_.push_back(won ? Cue::RaceWon : Cue::RaceLost);
        say({won ? 692 : 693});
        if (won) {
            say({703});  // "Du hast mich geschlagen ... eine der Zutaten"
        }
    }
}

// Kommt die Figur zu Nermal, hat er etwas zu sagen. Der Anlass im Programm (0x401F30) ist nicht
// vollständig geklärt; Auswahl und Abstand sind selbst gewählt.
void Session::remarkOnNermal() {
    bool near = false;
    for (const auto& creature : explorer_.creatures()) {
        const core::Vec3 offset = creature.position - explorer_.walker().feet;
        near = near || (creature.kind == world::CreatureKind::Nermal && creature.level == explorer_.level() &&
                        explorer_.present(creature) && !explorer_.race() &&
                        std::hypot(offset.x, offset.z) < kNermalRemarkReach);
    }
    if (near && !nermalNear_ && nermalRemark_ <= 0.0F && messages_.empty()) {
        nermalRemark_ = kNermalRemarkSeconds;
        if (nermalLine_++ % 2 == 0) {
            say({608});
        } else {
            say({609});
            say({610});
        }
    }
    nermalNear_ = near;
}

void Session::advance(float seconds, bool playing, BestTimes& best) {
    speedrun_.tick(seconds, playing);
    if (!messages_.empty() && playing) {
        messageSeconds_ -= seconds;
        if (messageSeconds_ <= 0.0F) {
            messages_.pop_front();
            if (!messages_.empty()) {
                messageSeconds_ = kMessageSeconds;
                spoken_ = messages_.front().textId;
            }
        }
    }
    if (!playing) {
        return;
    }
    played_ += seconds;
    odieSpeech_ -= seconds;
    pushSound_ -= seconds;
    if (playing && explorer_.pushing() && pushSound_ <= 0.0F) {
        cues_.push_back(Cue::Push);
        pushSound_ = kPushSoundSeconds;
    }
    nermalRemark_ -= seconds;
    collectEvents();
    remarkOnNermal();
    const auto list = tasks();
    const bool everyTask = std::ranges::all_of(list, &Task::done) &&
                           explorer_.errands().done() == explorer_.errands().total();
    bestImproved_ = speedrun_.reach(everyTask, allPiecesFound(explorer_), lasagnaComplete(explorer_.errands()), best) ||
                    bestImproved_;
    if (speedrun_.finished() && !announcedEverything_) {
        announcedEverything_ = true;
        say({682});  // "Du hast das Spiel geschafft"
        cues_.push_back(Cue::Done);
    }
}

bool Session::use(core::Vec3 facing) {
    if (explorer_.climbing()) {
        explorer_.toggleClimb();
        return false;
    }
    switch (explorer_.talk()) {
        case Talk::ArleneAsks:
            if (explorer_.arlene().stage() == 0) {
                say({627});
                say({630});
            }
            say({631 + explorer_.arlene().stage()});
            return false;
        case Talk::ArleneThanks:
            say({639});
            say({631 + explorer_.arlene().stage()});
            return false;
        case Talk::ArleneRewards:
            say({640});
            say({707});
            return false;
        case Talk::ArleneDone: say({641}); return false;
        case Talk::RaceStarts:
            say({607});
            cues_.push_back(Cue::RaceStart);
            return false;
        case Talk::RaceRunning: return false;
        case Talk::CliveAsks:
            say({642});
            say({643});
            return false;
        case Talk::CliveThanks: say({644}); return false;
        case Talk::Nobody: break;
    }
    if (explorer_.kickOdie(facing)) {
        return false;  // die Meldung kommt über takeOdieEvents
    }
    if (explorer_.kickSpider(facing)) {
        cues_.push_back(Cue::OdieKicked);
        return false;
    }
    if (const auto action = explorer_.useDoor(facing)) {
        cues_.push_back(action.locked ? Cue::Locked : Cue::Door);
        if (action.locked) {
            say({-1, Ui::Locked});
        }
        return false;
    }
    if (explorer_.toggleClimb()) {
        return false;
    }
    if (explorer_.useDrawer(facing)) {
        cues_.push_back(explorer_.lastDrawerOpened() ? Cue::Drawer : Cue::DrawerClosed);
        return false;
    }
    if (explorer_.useChest(facing)) {
        cues_.push_back(Cue::Chest);
        openedChest_ = true;
        return false;
    }
    if (explorer_.useGenerator()) {
        cues_.push_back(Cue::Door);
        return false;
    }
    if (explorer_.fixAerial()) {
        cues_.push_back(Cue::Done);
        return false;
    }
    if (!explorer_.atPuzzleTable()) {
        return false;
    }
    std::size_t found = 0;
    for (std::size_t i = 0; i < explorer_.pickups().size(); ++i) {
        found += explorer_.pickups()[i].kind == PickupKind::JigsawPiece && explorer_.isTaken(i) ? 1 : 0;
    }
    const auto board = boardToOpen(found, boards_);
    if (!board) {
        say({boardsSolved() == kJigsawBoards ? 705 : 704});  // "Perfekt!" bzw. "Die Puzzles sind überall verstreut"
        return false;
    }
    puzzleBoard_ = *board;
    return true;
}

bool Session::takeOpenedChest() {
    const bool was = openedChest_;
    openedChest_ = false;
    return was;
}

void Session::vacuum(core::Vec3 facing, bool held, float seconds) {
    const float was = explorer_.suction();
    if (held && was <= 0.0F) {
        cues_.push_back(Cue::Vacuum);  // der Sauger springt an (Tonliste 189)
    }
    explorer_.vacuum(facing, held, seconds);
    if (!held && was > 0.0F && explorer_.suction() <= 0.0F) {
        cues_.push_back(Cue::VacuumStop);  // der Sauger geht aus (Tonliste 188)
    }
}

}  // namespace garfield::game
