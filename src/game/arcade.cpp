#include "game/arcade.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace garfield::game {
namespace {

constexpr float kMaxStep = 1.0F / 240.0F;
constexpr float kMaxAngle = 60.0F * 3.14159265F / 180.0F;  // steilster Abprall am Rand des Schlägers
constexpr float kSpeedUp = 1.004F;                         // je zerstörtem Würfel
constexpr float kSpeedLimit = 1.5F;                        // höchstens das Anderthalbfache
constexpr float kTopMargin = 60.0F;
constexpr std::array<std::string_view, kArcadeLevels> kLevelNames{"easy", "normal", "hard"};

std::uint32_t next(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

}  // namespace

ArcadeRules arcadeRules(ArcadeLevel level) {
    switch (level) {
        case ArcadeLevel::Easy: return {5, 0, 380.0F, 150.0F, 620.0F};
        case ArcadeLevel::Normal: return {6, 1, 460.0F, 120.0F, 620.0F};
        case ArcadeLevel::Hard: return {8, 3, 560.0F, 90.0F, 620.0F};
    }
    return {};
}

ArcadeGame::ArcadeGame(ArcadeLevel level, std::uint32_t seed) : level_(level), rules_(arcadeRules(level)), seed_(seed | 1U) {
    const int columns = static_cast<int>(kFieldWidth / kBrick);
    for (int row = 0; row < rules_.rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            ArcadeBrick brick;
            brick.x = (static_cast<float>(column) - static_cast<float>(columns - 1) / 2.0F) * kBrick;
            brick.y = kFieldHeight / 2.0F - kTopMargin - kBrickHeight / 2.0F - static_cast<float>(row) * kBrickHeight;
            brick.type = rules_.rows - row;  // oben die wertvollsten
            brick.hits = row < rules_.toughRows ? 2 : 1;
            bricks_.push_back(brick);
        }
    }
    speed_ = rules_.ballSpeed;
    resetBall();
}

std::size_t ArcadeGame::bricksLeft() const {
    return static_cast<std::size_t>(std::ranges::count_if(bricks_, &ArcadeBrick::alive));
}

void ArcadeGame::resetBall() {
    phase_ = ArcadePhase::Serving;
    ballX_ = paddleX_;
    ballY_ = kPaddleY + kPaddleHeight / 2.0F + kBallRadius;
    velocityX_ = velocityY_ = 0.0F;
}

std::optional<int> ArcadeGame::grade() const {
    if (phase_ != ArcadePhase::Cleared) {
        return std::nullopt;
    }
    return std::clamp(lives_ - 1, 0, 2);
}

std::vector<ArcadeEvent> ArcadeGame::update(float seconds, float steer, bool launch) {
    std::vector<ArcadeEvent> events;
    if (phase_ == ArcadePhase::Cleared || phase_ == ArcadePhase::Over) {
        return events;
    }
    const float limit = (kFieldWidth - rules_.paddleWidth) / 2.0F;
    steer = std::clamp(steer, -1.0F, 1.0F);
    if (phase_ == ArcadePhase::Serving && launch) {
        // Schräg nach oben, die Seite nach der Saat.
        const float side = next(seed_) % 2 == 0 ? 1.0F : -1.0F;
        const float angle = (0.25F + static_cast<float>(next(seed_) % 100) / 400.0F) * side;
        velocityX_ = std::sin(angle) * speed_;
        velocityY_ = std::cos(angle) * speed_;
        phase_ = ArcadePhase::Playing;
        events.push_back(ArcadeEvent::BallServed);
    }
    while (seconds > 0.0F && phase_ != ArcadePhase::Cleared && phase_ != ArcadePhase::Over) {
        const float dt = std::min(seconds, kMaxStep);
        seconds -= dt;
        paddleX_ = std::clamp(paddleX_ + steer * rules_.paddleSpeed * dt, -limit, limit);
        if (phase_ == ArcadePhase::Serving) {
            ballX_ = paddleX_;
        } else {
            elapsed_ += dt;
            step(dt, events);
        }
    }
    return events;
}

void ArcadeGame::step(float seconds, std::vector<ArcadeEvent>& events) {
    ballX_ += velocityX_ * seconds;
    ballY_ += velocityY_ * seconds;

    const float side = kFieldWidth / 2.0F - kBallRadius;
    if (ballX_ < -side || ballX_ > side) {
        ballX_ = std::clamp(ballX_, -side, side);
        velocityX_ = -velocityX_;
        events.push_back(ArcadeEvent::WallHit);
    }
    const float top = kFieldHeight / 2.0F - kBallRadius;
    if (ballY_ > top) {
        ballY_ = top;
        velocityY_ = -velocityY_;
        events.push_back(ArcadeEvent::WallHit);
    }

    // Schläger: nur von oben, solange der Ball ihn noch nicht ganz passiert hat.
    const float surface = kPaddleY + kPaddleHeight / 2.0F;
    if (velocityY_ < 0.0F && ballY_ - kBallRadius <= surface && ballY_ > kPaddleY - kPaddleHeight / 2.0F &&
        std::abs(ballX_ - paddleX_) <= rules_.paddleWidth / 2.0F + kBallRadius) {
        const float offset = std::clamp((ballX_ - paddleX_) / (rules_.paddleWidth / 2.0F), -1.0F, 1.0F);
        // Ein kleiner Zufall pro Abprall verhindert Endlosschleifen, in denen der Ball immer dieselbe Bahn fliegt.
        const float jitter = (static_cast<float>(next(seed_) % 1000) / 1000.0F - 0.5F) * 0.12F;
        const float angle = std::clamp(kMaxAngle * offset + jitter, -kMaxAngle, kMaxAngle);
        velocityX_ = std::sin(angle) * speed_;
        velocityY_ = std::cos(angle) * speed_;
        ballY_ = surface + kBallRadius;
        events.push_back(ArcadeEvent::PaddleHit);
    }

    if (hitBricks(events) && bricksLeft() == 0) {
        phase_ = ArcadePhase::Cleared;
        events.push_back(ArcadeEvent::LevelCleared);
        return;
    }

    if (ballY_ < -kFieldHeight / 2.0F - kBallRadius) {
        events.push_back(ArcadeEvent::BallLost);
        if (--lives_ <= 0) {
            lives_ = 0;
            phase_ = ArcadePhase::Over;
            events.push_back(ArcadeEvent::GameOver);
        } else {
            resetBall();
        }
    }
}

bool ArcadeGame::hitBricks(std::vector<ArcadeEvent>& events) {
    for (auto& brick : bricks_) {
        if (!brick.alive) {
            continue;
        }
        const float dx = ballX_ - brick.x;
        const float dy = ballY_ - brick.y;
        const float overlapX = kBrick / 2.0F + kBallRadius - std::abs(dx);
        const float overlapY = kBrickHeight / 2.0F + kBallRadius - std::abs(dy);
        if (overlapX <= 0.0F || overlapY <= 0.0F) {
            continue;
        }
        // Ecken zählen nur, wenn der Ball sie wirklich berührt.
        const float cx = std::clamp(dx, -kBrick / 2.0F, kBrick / 2.0F);
        const float cy = std::clamp(dy, -kBrickHeight / 2.0F, kBrickHeight / 2.0F);
        if (std::abs(dx) > kBrick / 2.0F && std::abs(dy) > kBrickHeight / 2.0F &&
            (dx - cx) * (dx - cx) + (dy - cy) * (dy - cy) > kBallRadius * kBallRadius) {
            continue;
        }
        if (overlapX < overlapY) {
            ballX_ += dx > 0.0F ? overlapX : -overlapX;
            velocityX_ = dx > 0.0F ? std::abs(velocityX_) : -std::abs(velocityX_);
        } else {
            ballY_ += dy > 0.0F ? overlapY : -overlapY;
            velocityY_ = dy > 0.0F ? std::abs(velocityY_) : -std::abs(velocityY_);
        }
        if (--brick.hits <= 0) {
            brick.alive = false;
            score_ += brick.type * 10;
            speed_ = std::min(speed_ * kSpeedUp, rules_.ballSpeed * kSpeedLimit);
            const float length = std::hypot(velocityX_, velocityY_);
            velocityX_ *= speed_ / length;
            velocityY_ *= speed_ / length;
            events.push_back(ArcadeEvent::BrickBroken);
        } else {
            events.push_back(ArcadeEvent::BrickHit);
        }
        return true;
    }
    return false;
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