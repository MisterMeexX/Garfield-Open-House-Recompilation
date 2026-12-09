#include "game/arcade.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace garfield::game {
namespace {

constexpr float kFrame = 1.0F / 50.0F;               // das Original rechnet in Bildern zu 50 je Sekunde
constexpr float kFastFall = 2.1F / kFrame / kFrame;   // Beschleunigung beim schnellen Fallen (2,1 je Bild)
constexpr float kClearStep = 4.0F * kFrame;          // je vier Bilder verschwindet ein Würfel
constexpr int kPraiseScore = 13;
constexpr std::array<std::string_view, kArcadeLevels> kLevelNames{"easy", "normal", "hard"};

}  // namespace

ArcadeRules arcadeRules(ArcadeLevel level) {
    // 0x380720: Stufe 0 = 5 Farben, 1 = 6, 2 = 8; 0x381788: Einheiten je Bild = (Stufe + 3) * 2.
    constexpr std::array<int, kArcadeLevels> kTypes{5, 6, 8};
    const auto index = static_cast<std::size_t>(level);
    return {kTypes[index], static_cast<float>((static_cast<int>(index) + 3) * 2)};
}

int roundScore(ArcadeLevel level, int cleared) {
    // 0x380DC0: n(n+1)/2 mal (Stufe + 1).
    return cleared * (cleared + 1) / 2 * (static_cast<int>(level) + 1);
}

float cellX(int column) { return (static_cast<float>(column) - static_cast<float>(kWellColumns - 1) / 2.0F) * kCell; }
float cellY(int row) { return (static_cast<float>(row) - static_cast<float>(kWellRows - 1) / 2.0F) * kCell; }

ArcadeGame::ArcadeGame(ArcadeLevel level, std::uint32_t seed)
    : level_(level), rules_(arcadeRules(level)), seed_(seed | 1U) {
    grid_.fill(-1);
    spawn();
}

std::uint32_t ArcadeGame::random() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return seed_;
}

int ArcadeGame::cell(int column, int row) const {
    if (column < 0 || column >= kWellColumns || row < 0 || row >= kWellRows) {
        return -1;
    }
    return grid_[static_cast<std::size_t>(row * kWellColumns + column)];
}

bool ArcadeGame::free(int column, int row) const {
    // Außerhalb des Brunnens gilt als belegt, nur über dem oberen Rand ist Platz.
    if (row >= kWellRows) {
        return column >= 0 && column < kWellColumns;
    }
    return column >= 0 && column < kWellColumns && row >= 0 && cell(column, row) < 0;
}

bool ArcadeGame::spawn() {
    // 0x3805E0: zufällige Spalte; ist Zeile 13 belegt, folgt die nächste (fünf Versuche).
    int column = static_cast<int>(random() % kWellColumns);
    int tries = 0;
    while (tries < kWellColumns && cell(column, kSpawnRow) >= 0) {
        column = (column + 1) % kWellColumns;
        ++tries;
    }
    if (tries == kWellColumns) {
        stackActive_ = false;
        phase_ = ArcadePhase::Over;
        return false;
    }
    // Drei verschiedene Farben (0x380768).
    std::array<bool, 8> used{};
    for (int i = 0; i < kStackSize; ++i) {
        int type = 0;
        do {
            type = static_cast<int>(random() % static_cast<std::uint32_t>(rules_.types));
        } while (used[static_cast<std::size_t>(type)]);
        used[static_cast<std::size_t>(type)] = true;
        stackTypes_[static_cast<std::size_t>(i)] = type;
    }
    stackColumn_ = column;
    stackY_ = cellY(kWellRows - 1);
    stackSpeed_ = rules_.unitsPerFrame / kFrame;
    stackActive_ = true;
    return true;
}

int ArcadeGame::restRow(int column) const {
    int row = 0;
    while (row < kWellRows && cell(column, row) >= 0) {
        ++row;
    }
    return row;
}

bool ArcadeGame::canMoveTo(int column) const {
    if (column < 0 || column >= kWellColumns) {
        return false;
    }
    // Jeder der drei Würfel braucht die Zellen frei, die er in der Zielspalte überdeckt.
    for (int i = 0; i < kStackSize; ++i) {
        const float centre = stackY_ - static_cast<float>(i) * kCell;
        const int low = static_cast<int>(std::floor((centre - kCell / 2.0F - cellY(0) + kCell / 2.0F) / kCell + 0.001F));
        const int high = static_cast<int>(std::ceil((centre + kCell / 2.0F - cellY(0) + kCell / 2.0F) / kCell - 0.001F)) - 1;
        for (int row = low; row <= high; ++row) {
            if (!free(column, row)) {
                return false;
            }
        }
    }
    return true;
}

std::vector<ArcadeEvent> ArcadeGame::update(float seconds, int move, bool rotate, bool fast) {
    std::vector<ArcadeEvent> events;
    if (phase_ == ArcadePhase::Over) {
        return events;
    }
    if (phase_ == ArcadePhase::Clearing) {
        clearTimer_ -= seconds;
        while (clearTimer_ <= 0.0F && !marked_.empty()) {
            const auto removed = marked_.back();
            marked_.pop_back();
            at(removed.col, removed.row) = -1;
            clearTimer_ += kClearStep;
        }
        if (marked_.empty()) {
            settle();
            const int points = findMatches();
            if (points > 0) {
                turnScore_ += points;
                clearTimer_ = kClearStep;
            } else {
                // Zugende: Punkte gutschreiben, Lob, nächster Stapel.
                if (turnScore_ > 0) {
                    score_ += turnScore_;
                    events.push_back(ArcadeEvent::Scored);
                    if (turnScore_ >= kPraiseScore) {
                        praise_ = static_cast<int>(random() % 3);
                        events.push_back(ArcadeEvent::Praise);
                    }
                }
                turnScore_ = 0;
                phase_ = ArcadePhase::Falling;
                if (!spawn()) {
                    events.push_back(ArcadeEvent::GameOver);
                }
            }
        }
        return events;
    }

    if (move != 0 && canMoveTo(stackColumn_ + move)) {
        stackColumn_ += move;
    }
    if (rotate) {
        std::rotate(stackTypes_.begin(), stackTypes_.begin() + 1, stackTypes_.end());
        events.push_back(ArcadeEvent::Rotated);
    }
    if (fast) {
        stackSpeed_ += kFastFall * seconds;
    } else {
        stackSpeed_ = std::max(stackSpeed_, rules_.unitsPerFrame / kFrame);
    }
    stackY_ -= stackSpeed_ * seconds;
    // Der unterste Würfel liegt auf, sobald seine Mitte die Höhe der freien Zelle erreicht.
    const float bottom = stackY_ - static_cast<float>(kStackSize - 1) * kCell;
    if (bottom <= cellY(restRow(stackColumn_))) {
        land(events);
    }
    return events;
}

void ArcadeGame::land(std::vector<ArcadeEvent>& events) {
    const int base = restRow(stackColumn_);
    for (int i = 0; i < kStackSize; ++i) {
        const int row = base + (kStackSize - 1 - i);
        if (row < kWellRows) {
            at(stackColumn_, row) = stackTypes_[static_cast<std::size_t>(i)];
        }
    }
    stackActive_ = false;
    events.push_back(ArcadeEvent::Landed);
    const int points = findMatches();
    if (points > 0) {
        turnScore_ = points;
        phase_ = ArcadePhase::Clearing;
        clearTimer_ = kClearStep;
        return;
    }
    if (!spawn()) {
        events.push_back(ArcadeEvent::GameOver);
    }
}

int ArcadeGame::findMatches() {
    marked_.clear();
    std::array<bool, kWellColumns * kWellRows> flagged{};
    // Waagerecht, senkrecht und beide Diagonalen (0x380B78 bis 0x380BCC).
    constexpr std::array<std::array<int, 2>, 4> kDirections{{{1, 0}, {0, 1}, {1, 1}, {1, -1}}};
    for (int row = 0; row < kWellRows; ++row) {
        for (int column = 0; column < kWellColumns; ++column) {
            const int type = cell(column, row);
            if (type < 0) {
                continue;
            }
            for (const auto& [dx, dy] : kDirections) {
                // Nur vom Anfang einer Reihe aus zählen.
                if (cell(column - dx, row - dy) == type) {
                    continue;
                }
                int length = 0;
                while (cell(column + dx * length, row + dy * length) == type) {
                    ++length;
                }
                if (length >= 3) {
                    for (int i = 0; i < length; ++i) {
                        flagged[static_cast<std::size_t>((row + dy * i) * kWellColumns + column + dx * i)] = true;
                    }
                }
            }
        }
    }
    for (int row = 0; row < kWellRows; ++row) {
        for (int column = 0; column < kWellColumns; ++column) {
            if (flagged[static_cast<std::size_t>(row * kWellColumns + column)]) {
                marked_.push_back({column, row});
            }
        }
    }
    // Der Rest wird von hinten abgeräumt (pop_back); oben zuerst, damit nichts in der Luft hängt.
    std::ranges::sort(marked_, [](const ArcadeCell& a, const ArcadeCell& b) { return a.row < b.row; });
    return roundScore(level_, static_cast<int>(marked_.size()));
}

void ArcadeGame::settle() {
    for (int column = 0; column < kWellColumns; ++column) {
        int target = 0;
        for (int row = 0; row < kWellRows; ++row) {
            if (cell(column, row) >= 0) {
                if (row != target) {
                    at(column, target) = cell(column, row);
                    at(column, row) = -1;
                }
                ++target;
            }
        }
    }
}

std::optional<int> ArcadeGame::takePraise() {
    const auto result = praise_;
    praise_.reset();
    return result;
}
bool ArcadeScores::qualifies(ArcadeLevel level, int score) const {
    if (score <= 0) {
        return false;
    }
    const auto& list = table(level);
    return list.size() < kArcadeScoresPerLevel || score > list.back().score;
}

std::optional<std::size_t> ArcadeScores::add(ArcadeLevel level, std::string_view name, int score) {
    if (!qualifies(level, score)) {
        return std::nullopt;
    }
    auto& list = tables_[static_cast<std::size_t>(level)];
    // Gleiche Punkte stehen hinter dem, der sie zuerst hatte.
    auto place = std::ranges::find_if(list, [score](const ArcadeScore& entry) { return score > entry.score; });
    const auto rank = static_cast<std::size_t>(place - list.begin());
    list.insert(place, {std::string(name.substr(0, kArcadeNameLength)), score});
    if (list.size() > kArcadeScoresPerLevel) {
        list.pop_back();
    }
    return rank;
}

std::string ArcadeScores::write() const {
    std::ostringstream out;
    for (std::size_t level = 0; level < kArcadeLevels; ++level) {
        for (const auto& entry : tables_[level]) {
            out << kLevelNames[level] << ' ' << (entry.name.empty() ? "---" : entry.name) << ' ' << entry.score << '\n';
        }
    }
    return out.str();
}

ArcadeScores ArcadeScores::parse(std::string_view text) {
    ArcadeScores scores;
    std::istringstream in{std::string(text)};
    std::string levelName;
    std::string name;
    int score = 0;
    while (in >> levelName >> name >> score) {
        const auto found = std::ranges::find(kLevelNames, levelName);
        if (found == kLevelNames.end() || score <= 0) {
            continue;
        }
        scores.add(static_cast<ArcadeLevel>(found - kLevelNames.begin()), name, score);
    }
    return scores;
}

void NameEntry::next() { letter_ = letter_ == 'Z' ? 'A' : static_cast<char>(letter_ + 1); }
void NameEntry::previous() { letter_ = letter_ == 'A' ? 'Z' : static_cast<char>(letter_ - 1); }

void NameEntry::confirm() {
    if (!done()) {
        name_.push_back(letter_);
    }
}

void NameEntry::erase() {
    if (!name_.empty()) {
        name_.pop_back();
    }
}

}  // namespace garfield::game