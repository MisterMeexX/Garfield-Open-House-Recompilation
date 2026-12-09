#include "game/jigsaw.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <utility>

namespace garfield::game {
namespace {

constexpr std::array<std::pair<int, int>, 3> kGrids{{{6, 8}, {5, 6}, {4, 5}}};

}  // namespace

JigsawBoard::JigsawBoard(int board, std::uint32_t seed) : board_(std::clamp(board, 0, 2)), seed_(seed) {
    const auto [columns, rows] = kGrids[static_cast<std::size_t>(board_)];
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            targets_.push_back({(static_cast<float>(column) + 0.5F) * kJigsawWidth / static_cast<float>(columns),
                                (static_cast<float>(row) + 0.5F) * kJigsawHeight / static_cast<float>(rows)});
        }
    }
    placed_.assign(targets_.size(), false);
    order_.resize(targets_.size());
    std::iota(order_.begin(), order_.end(), 0);
    // Fisher-Yates mit kleinem Xorshift, damit dieselbe Saat dasselbe Fach ergibt.
    std::uint32_t state = seed | 1U;
    for (std::size_t i = order_.size() - 1; i > 0; --i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        std::swap(order_[i], order_[state % (i + 1)]);
    }
    rebuildTray();
}

std::optional<std::size_t> boardToOpen(std::size_t piecesFound, std::span<const JigsawBoard> boards) {
    if (piecesFound < kPiecesForTable) {
        return std::nullopt;
    }
    for (std::size_t i = boards.size(); i-- > 0;) {
        if (!boards[i].solved()) {
            return i;
        }
    }
    return std::nullopt;
}

void JigsawBoard::setTargets(std::span<const JigsawPoint> targets) {
    if (targets.size() != targets_.size()) {
        return;  // eine Maske, die nicht zur Zahl der Teile passt, wird nicht benutzt
    }
    targets_.assign(targets.begin(), targets.end());
}

void JigsawBoard::rebuildTray() {
    tray_.clear();
    for (const int piece : order_) {
        if (!placed_[static_cast<std::size_t>(piece)]) {
            tray_.push_back(piece);
        }
    }
    trayIndex_ = tray_.empty() ? 0 : std::min(trayIndex_, tray_.size() - 1);
}

int JigsawBoard::placed() const { return static_cast<int>(std::ranges::count(placed_, true)); }

std::optional<int> JigsawBoard::current() const {
    return tray_.empty() ? std::nullopt : std::optional(tray_[trayIndex_]);
}

void JigsawBoard::browse(int step) {
    if (carrying_ || tray_.empty()) {
        return;
    }
    const auto count = static_cast<int>(tray_.size());
    trayIndex_ = static_cast<std::size_t>((static_cast<int>(trayIndex_) + step % count + count) % count);
}

void JigsawBoard::moveHand(float dx, float dy) {
    hand_.x = std::clamp(hand_.x + dx, 0.0F, kJigsawWidth);
    hand_.y = std::clamp(hand_.y + dy, 0.0F, kJigsawHeight);
}

Drop JigsawBoard::accept() {
    if (!carrying_) {
        if (tray_.empty()) {
            return Drop::Nothing;
        }
        carrying_ = true;
        return Drop::Picked;
    }
    const int piece = tray_[trayIndex_];
    const JigsawPoint at = targets_[static_cast<std::size_t>(piece)];
    if (std::hypot(hand_.x - at.x, hand_.y - at.y) > kJigsawSnap) {
        return Drop::Rejected;
    }
    placed_[static_cast<std::size_t>(piece)] = true;
    carrying_ = false;
    rebuildTray();
    return solved() ? Drop::Done : Drop::Placed;
}

bool JigsawBoard::giveBack() {
    return std::exchange(carrying_, false);
}

std::vector<int> JigsawBoard::placedPieces() const {
    std::vector<int> result;
    for (std::size_t piece = 0; piece < placed_.size(); ++piece) {
        if (placed_[piece]) {
            result.push_back(static_cast<int>(piece));
        }
    }
    return result;
}

void JigsawBoard::restore(std::span<const int> placed) {
    placed_.assign(placed_.size(), false);
    for (const int piece : placed) {
        if (piece >= 0 && static_cast<std::size_t>(piece) < placed_.size()) {
            placed_[static_cast<std::size_t>(piece)] = true;
        }
    }
    carrying_ = false;
    trayIndex_ = 0;
    rebuildTray();
}

void JigsawBoard::solve() {
    placed_.assign(placed_.size(), true);
    carrying_ = false;
    rebuildTray();
}

}  // namespace garfield::game