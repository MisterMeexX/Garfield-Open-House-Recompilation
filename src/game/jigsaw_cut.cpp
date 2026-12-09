#include "game/jigsaw_cut.h"

#include <algorithm>
#include <utility>

namespace garfield::game {

std::vector<PieceShape> cutPieces(std::span<const std::uint32_t> mask, int width, int height, int minPixels) {
    std::vector<PieceShape> pieces;
    if (width <= 0 || height <= 0 || mask.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        return pieces;
    }
    const auto index = [width](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); };
    std::vector<bool> seen(mask.size(), false);
    std::vector<std::pair<int, int>> stack;
    std::vector<std::pair<int, int>> region;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (seen[index(x, y)] || (mask[index(x, y)] >> 24) == 0) {
                continue;
            }
            const std::uint32_t color = mask[index(x, y)];
            region.clear();
            stack.assign(1, {x, y});
            seen[index(x, y)] = true;
            while (!stack.empty()) {
                const auto [cx, cy] = stack.back();
                stack.pop_back();
                region.emplace_back(cx, cy);
                for (const auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                    const int nx = cx + dx;
                    const int ny = cy + dy;
                    if (nx >= 0 && ny >= 0 && nx < width && ny < height && !seen[index(nx, ny)] &&
                        mask[index(nx, ny)] == color) {
                        seen[index(nx, ny)] = true;
                        stack.emplace_back(nx, ny);
                    }
                }
            }
            if (static_cast<int>(region.size()) < minPixels) {
                continue;
            }
            int left = width;
            int top = height;
            int right = 0;
            int bottom = 0;
            for (const auto [px, py] : region) {
                left = std::min(left, px);
                right = std::max(right, px);
                top = std::min(top, py);
                bottom = std::max(bottom, py);
            }
            PieceShape piece;
            piece.x = left;
            piece.y = top;
            piece.width = right - left + 1;
            piece.height = bottom - top + 1;
            piece.coverage.assign(static_cast<std::size_t>(piece.width) * static_cast<std::size_t>(piece.height), 0);
            for (const auto [px, py] : region) {
                piece.coverage[static_cast<std::size_t>(py - top) * static_cast<std::size_t>(piece.width) +
                               static_cast<std::size_t>(px - left)] = 255;
            }
            pieces.push_back(std::move(piece));
        }
    }
    return pieces;
}

}  // namespace garfield::game