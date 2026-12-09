#include "hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/ui_text.h"

namespace garfield::app {
namespace {

using game::Screen;
using game::Ui;
using render::Align;
using render::rgba;

constexpr std::uint32_t kWhite = rgba(255, 255, 255);
constexpr std::uint32_t kYellow = rgba(255, 214, 40);
constexpr std::uint32_t kGrey = rgba(150, 150, 150);
constexpr std::uint32_t kGreen = rgba(110, 230, 90);
constexpr std::uint32_t kShadow = rgba(0, 0, 0, 200);
constexpr std::uint32_t kPanel = rgba(10, 20, 30, 185);

// Alle Maße gelten für 720 Zeilen und wachsen mit dem Fenster.
struct Painter {
    const HudContext& context;
    render::Font font;
    float unit;

    explicit Painter(const HudContext& source)
        : context(source), font(source.assets.font(source.settings.language)),
          unit(std::min(source.height / 720.0F, source.width / 960.0F)) {}

    std::string own(Ui id) const { return std::string(game::uiText(context.settings.language, id)); }

    void text(std::string_view line, float x, float y, float size, std::uint32_t color = kWhite,
              Align align = Align::Left, bool digits = false) const {
        const float offset = std::max(1.0F, size / 14.0F);
        context.overlay.text(font, line, x + offset, y + offset, size, kShadow, align, digits);
        context.overlay.text(font, line, x, y, size, color, align, digits);
    }

    float width(std::string_view line, float size) const {
        return font.glyphs ? render::textWidth(*font.glyphs, line, size) : 0.0F;
    }

    // Verkleinert die Schrift, bis die Zeile in `room` passt.
    float fit(std::string_view line, float size, float room) const {
        const float needed = width(line, size);
        return needed > room && needed > 0.0F ? size * room / needed : size;
    }

    // Umgebrochener, zentrierter Textblock (max. 78 % Fensterbreite), dessen Unterkante bei `bottom` liegt.
    void subtitle(std::string_view line, float bottom) const {
        if (!font.glyphs || line.empty()) {
            return;
        }
        const float size = 30.0F * unit;
        const float maxTextWidth = context.width * 0.78F;
        const auto lines = render::wrapText(*font.glyphs, line, size, maxTextWidth);
        float widest = 0.0F;
        for (const auto& part : lines) {
            widest = std::max(widest, width(part, size));
        }
        const float padX = 24.0F * unit;
        const float padY = 12.0F * unit;
        const float lineHeight = size * 1.1F;
        const float blockHeight = static_cast<float>(lines.size()) * lineHeight;
        const float top = bottom - blockHeight;
        const float boxWidth = widest + padX * 2.0F;
        context.overlay.rect((context.width - boxWidth) / 2.0F, top - padY, boxWidth, blockHeight + padY * 2.0F,
                             kPanel);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            text(lines[i], context.width / 2.0F, top + static_cast<float>(i) * lineHeight, size, kWhite,
                 Align::Center);
        }
    }
};

std::string count(std::size_t done, std::size_t total) {
    return std::to_string(done) + "/" + std::to_string(total);
}

std::string clock(float seconds) {
    const int total = static_cast<int>(std::ceil(seconds));
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", total / 60, total % 60);
    return text;
}

std::string messageText(const Painter& painter, const game::Message& message) {
    if (message.textId >= 0) {
        return std::string(painter.context.texts.line(message.textId));
    }
    return message.ui == Ui::Count ? std::string{} : painter.own(message.ui);
}

// Oben rechts: Speedrun-Uhr mit Zwischenzeiten, darunter der Haus-Timer.
void drawClocks(const Painter& painter) {
    const auto& context = painter.context;
    const float u = painter.unit;
    const float right = context.width - 18.0F * u;
    float y = 14.0F * u;
    if (context.settings.speedrun) {
        const auto& run = context.session.speedrun();
        painter.text(game::formatTime(run.elapsed()), right, y, 46.0F * u,
                     run.finished() ? kGreen : run.valid() ? kWhite : kGrey, Align::Right, true);
        y += 48.0F * u;
        const std::array<std::pair<game::Goal, Ui>, 3> goals{{{game::Goal::Tasks, Ui::SpeedrunGoalTasks},
                                                              {game::Goal::Jigsaw, Ui::SpeedrunGoalPieces},
                                                              {game::Goal::Lasagna, Ui::SpeedrunGoalLasagna}}};
        for (const auto& [goal, label] : goals) {
            const auto split = run.split(goal);
            const auto best = context.best.seconds[static_cast<std::size_t>(goal)];
            if (!split && !best) {
                continue;
            }
            const std::string value = split ? game::formatTime(*split)
                                            : painter.own(Ui::BestTime) + " " + game::formatTime(*best);
            painter.text(painter.own(label) + "  " + value, right, y, 20.0F * u, split ? kGreen : kGrey,
                         Align::Right, true);
            y += 22.0F * u;
        }
        y += 6.0F * u;
    }
    if (game::timerSeconds(context.settings.timer) > 0.0F) {
        const float left = context.session.timeLeft(context.settings);
        painter.text(painter.own(Ui::TimeLeft) + " " + clock(left), right, y, 26.0F * u,
                     left < 300.0F ? kYellow : kWhite, Align::Right, true);
    }
}

void drawProgress(const Painter& painter) {
    const auto& explorer = painter.context.session.explorer();
    const float u = painter.unit;
    std::size_t keys = 0;
    std::size_t keyTotal = 0;
    std::size_t pieces = 0;
    std::size_t pieceTotal = 0;
    for (std::size_t i = 0; i < explorer.pickups().size(); ++i) {
        const auto kind = explorer.pickups()[i].kind;
        const bool taken = explorer.isTaken(i);
        if (kind == world::PickupKind::Key) {
            ++keyTotal;
            keys += taken ? 1 : 0;
        } else if (kind == world::PickupKind::JigsawPiece) {
            ++pieceTotal;
            pieces += taken ? 1 : 0;
        }
    }
    const std::array<std::string, 3> lines{
        painter.own(Ui::Keys) + "  " + count(keys, keyTotal),
        painter.own(Ui::Pieces) + "  " + count(pieces, pieceTotal),
        painter.own(Ui::Tidied) + "  " + count(explorer.errands().done(), explorer.errands().total())};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        painter.text(lines[i], 44.0F * u, (14.0F + 24.0F * static_cast<float>(i)) * u, 24.0F * u);
    }
}

// Unten links, was Garfield bei sich trägt.
void drawCarried(const Painter& painter) {
    const auto& context = painter.context;
    const float size = 48.0F * painter.unit;
    const float gap = 5.0F * painter.unit;
    float x = gap;
    float y = context.height - size - gap;
    for (const auto& item : context.session.explorer().carried()) {
        const std::size_t icon = context.assets.icon(item);
        if (icon == render::kNoImage) {
            continue;
        }
        if (x + size > context.width * 0.3F) {
            x = gap;
            y -= size + gap;
        }
        context.overlay.image(icon, x, y, size, size);
        x += size + gap;
    }
}

void drawRace(const Painter& painter) {
    const auto& context = painter.context;
    const auto& race = context.session.explorer().race();
    if (!race) {
        return;
    }
    const float u = painter.unit;
    const float middle = context.width / 2.0F;
    if (race->state() == world::Race::State::Countdown) {
        painter.text(std::to_string(static_cast<int>(std::ceil(race->countdown()))), middle,
                     context.height * 0.3F, 110.0F * u, kYellow, Align::Center);
        return;
    }
    // "Runde %d" bzw. "Letzte Runde" aus den Texten des Spiels.
    std::string lap(context.texts.line(race->lap() + 1 >= world::Race::kLaps ? 695 : 689));
    if (const auto at = lap.find("%d"); at != std::string::npos) {
        lap.replace(at, 2, std::to_string(race->lap() + 1));
    }
    painter.text(lap, middle, 18.0F * u, 36.0F * u, kYellow, Align::Center);
}

void drawJigsaw(const Painter& painter, std::size_t index) {
    const auto& context = painter.context;
    const auto& board = context.session.board(index);
    const auto& art = context.assets.jigsawArt(index);
    const float u = painter.unit;
    auto& overlay = context.overlay;
    overlay.rect(0, 0, context.width, context.height, rgba(0, 0, 0));
    overlay.image(context.assets.jigsawBackground(), 0, 0, context.width, context.height);

    // Das Brett links, rechts das Fach mit dem gewählten Teil. Das Bild ist 426 x 321 Pixel groß.
    const float scale = std::min((context.width * 0.64F) / game::kJigsawWidth,
                                 (context.height - 170.0F * u) / game::kJigsawHeight);
    const float width = game::kJigsawWidth * scale;
    const float height = game::kJigsawHeight * scale;
    const float left = context.width * 0.04F;
    const float top = 80.0F * u;
    overlay.rect(left - 6.0F * u, top - 6.0F * u, width + 12.0F * u, height + 12.0F * u, rgba(0, 0, 0, 150));
    overlay.image(art.board, left, top, width, height);

    const auto place = [&](const PieceArt& piece, float x, float y, std::uint32_t color) {
        overlay.image(piece.texture, x, y, static_cast<float>(piece.width) * scale,
                      static_cast<float>(piece.height) * scale, color);
    };
    for (int piece = 0; piece < board.pieces() && piece < static_cast<int>(art.pieces.size()); ++piece) {
        if (board.isPlaced(piece)) {
            const auto& shape = art.pieces[static_cast<std::size_t>(piece)];
            place(shape, left + static_cast<float>(shape.x) * scale, top + static_cast<float>(shape.y) * scale, kWhite);
        }
    }

    // Fach: das gewählte Teil mit Pfeilen und der Zahl der übrigen.
    const float trayLeft = left + width + 40.0F * u;
    const float trayWidth = context.width - trayLeft - 24.0F * u;
    const float trayTop = top + 60.0F * u;
    overlay.rect(trayLeft, trayTop, trayWidth, 190.0F * u, kPanel);
    const auto current = board.current();
    if (current && *current < static_cast<int>(art.pieces.size())) {
        const auto& shape = art.pieces[static_cast<std::size_t>(*current)];
        const float fit = std::min(1.6F * scale, std::min((trayWidth - 90.0F * u) / static_cast<float>(shape.width),
                                                          (150.0F * u) / static_cast<float>(shape.height)));
        if (!board.carrying()) {
            place(shape, trayLeft + (trayWidth - static_cast<float>(shape.width) * fit) / 2.0F,
                  trayTop + (190.0F * u - static_cast<float>(shape.height) * fit) / 2.0F, kWhite);
        }
        painter.text("<", trayLeft + 14.0F * u, trayTop + 70.0F * u, 48.0F * u, kYellow);
        painter.text(">", trayLeft + trayWidth - 40.0F * u, trayTop + 70.0F * u, 48.0F * u, kYellow);
    }
    painter.text(std::to_string(board.tray().size()), trayLeft + trayWidth / 2.0F, trayTop + 196.0F * u, 30.0F * u,
                 kWhite, Align::Center);

    // Das gegriffene Teil hängt an der Hand, darüber die Hand selbst.
    const auto hand = board.hand();
    const float handX = left + hand.x * scale;
    const float handY = top + hand.y * scale;
    if (board.carrying() && current && *current < static_cast<int>(art.pieces.size())) {
        const auto& shape = art.pieces[static_cast<std::size_t>(*current)];
        place(shape, handX - static_cast<float>(shape.width) * scale / 2.0F,
              handY - static_cast<float>(shape.height) * scale / 2.0F, kWhite);
    }
    if (!board.solved()) {
        const float size = 54.0F * u;
        overlay.image(context.assets.jigsawHand(board.carrying() ? 1 : 0), handX - size * 0.3F, handY - size * 0.2F,
                      size * 58.0F / 54.0F, size);
    }

    // Vorlage klein oben rechts.
    overlay.image(art.picture, context.width - 150.0F * u, 8.0F * u, 140.0F * u, 105.0F * u);
    painter.text(std::string(context.texts.line(50)), context.width / 2.0F, 18.0F * u, 40.0F * u, kYellow,
                 Align::Center);
    painter.text(count(static_cast<std::size_t>(board.placed()), static_cast<std::size_t>(board.pieces())),
                 left + width / 2.0F, top + height + 14.0F * u, 34.0F * u, board.solved() ? kGreen : kWhite,
                 Align::Center);
}
}  // namespace

void drawPlaying(const HudContext& context, std::string_view help, std::string_view notice) {
    const Painter painter(context);
    const float u = painter.unit;
    drawProgress(painter);
    drawClocks(painter);
    drawCarried(painter);
    drawRace(painter);
    float bottom = context.height - 70.0F * u;
    if (const auto* message = context.session.message()) {
        painter.subtitle(messageText(painter, *message), bottom);
    }
    if (!notice.empty()) {
        painter.text(notice, context.width / 2.0F, context.height * 0.2F, 30.0F * u, kGreen, Align::Center);
    }
    if (!help.empty()) {
        painter.text(help, context.width / 2.0F, context.height - 28.0F * u,
                     painter.fit(help, 20.0F * u, context.width * 0.9F), kWhite, Align::Center);
    }
}

void drawArcade(const HudContext& context, const ArcadeHud& arcade) {
    const Painter painter(context);
    const float u = painter.unit;
    const auto& game = arcade.game;
    const auto& texts = context.texts;
    const float centre = context.width / 2.0F;

    painter.text(std::string(texts.line(156)) + " " + std::to_string(game.score()), 24.0F * u, 16.0F * u, 40.0F * u,
                 kYellow, Align::Left, true);

    const auto panel = [&](float top, float height, float widthUnits) {
        context.overlay.rect(centre - widthUnits * u / 2.0F, top, widthUnits * u, height, kPanel);
    };
    const auto finish = [&](std::string_view headline) {
        panel(context.height * 0.28F, 250.0F * u, 760.0F);
        painter.text(headline, centre, context.height * 0.28F + 22.0F * u,
                     painter.fit(headline, 64.0F * u, 720.0F * u), kYellow, Align::Center);
        std::string line(texts.line(155));
        if (const auto at = line.find("%d"); at != std::string::npos) {
            line.replace(at, 2, std::to_string(game.score()));
        }
        painter.text(line, centre, context.height * 0.28F + 110.0F * u, painter.fit(line, 40.0F * u, 700.0F * u),
                     kWhite, Align::Center, true);
    };

    if (arcade.entry != nullptr) {
        finish(texts.line(arcade.newScore ? 153 : 152));
        const float y = context.height * 0.28F + 165.0F * u;
        std::string name = arcade.entry->name();
        if (!arcade.entry->done()) {
            // Der gewählte Buchstabe blinkt hinter den bestätigten.
            if (static_cast<int>(context.seconds * 3.0F) % 2 == 0) {
                name.push_back(arcade.entry->letter());
            } else {
                name.push_back('_');
            }
        }
        painter.text(name, centre, y, 56.0F * u, kWhite, Align::Center);
        painter.text(painter.own(Ui::ArcadeEnterName), centre, y + 62.0F * u, 24.0F * u, kGrey, Align::Center);
        return;
    }
    if (game.phase() == game::ArcadePhase::Over) {
        finish(texts.line(152));
    } else if (arcade.praise) {
        // Text 149 bis 151: GOOD JOB! / OUTSTANDING! / SUPERB!
        const auto line = texts.line(149 + static_cast<std::size_t>(*arcade.praise));
        painter.text(line, centre, context.height * 0.14F, painter.fit(line, 72.0F * u, 700.0F * u), kGreen,
                     Align::Center);
    }
    const auto help = painter.own(Ui::ArcadeKeys);
    painter.text(help, centre, context.height - 28.0F * u, painter.fit(help, 20.0F * u, context.width * 0.9F), kWhite,
                 Align::Center);
}
void drawMenu(const HudContext& context, const game::Menu& menu, const game::MenuContext& menuContext,
              std::string_view notice) {
    if (menu.screen() == Screen::Jigsaw) {
        drawJigsaw(Painter(context), menu.jigsawBoard());
        return;
    }
    const Painter painter(context);
    const float u = painter.unit;
    auto& overlay = context.overlay;
    const bool title = menu.screen() == Screen::Title;
    const auto lines = menu.lines(menuContext);

    float centre = context.width / 2.0F;
    float panelWidth = 620.0F * u;
    if (menu.screen() == Screen::Options || menu.screen() == Screen::Chest) {
        panelWidth = 780.0F * u;
    } else if (menu.screen() == Screen::Tasks) {
        panelWidth = 820.0F * u;
    } else if (menu.screen() == Screen::Results) {
        panelWidth = 920.0F * u;
    }
    // Im Titelbild steht das Bild links und das Menü rechts daneben.
    if (title) {
        overlay.rect(0, 0, context.width, context.height, rgba(0, 0, 0));
        overlay.image(context.assets.menuBackground(), 0, 0, context.width, context.height);
        const float artHeight = std::min(context.height * 0.82F, context.width * 0.62F * 0.75F);
        const float artWidth = artHeight * 4.0F / 3.0F;
        overlay.image(context.assets.titleArt(), 24.0F * u, (context.height - artHeight) / 2.0F, artWidth,
                      artHeight);
        panelWidth = std::max(300.0F * u, context.width - artWidth - 80.0F * u);
        centre = context.width - panelWidth / 2.0F - 24.0F * u;
    } else if (menu.screen() == Screen::Languages || context.backdrop) {
        overlay.rect(0, 0, context.width, context.height, rgba(0, 0, 0));
        overlay.image(context.assets.menuBackground(), 0, 0, context.width, context.height);
    } else {
        overlay.rect(0, 0, context.width, context.height, rgba(0, 0, 0, 120));
    }

    const bool compact = menu.screen() == Screen::Tasks;
    const float row = (compact ? 27.0F : 46.0F) * u;
    const float size = (compact ? 23.0F : 34.0F) * u;
    const float head = title ? 0.0F : 70.0F * u;
    const float panelHeight = head + row * static_cast<float>(lines.size()) + 30.0F * u;
    const float top = std::max(8.0F * u, (context.height - panelHeight) / 2.0F);
    const float left = centre - panelWidth / 2.0F;
    overlay.rect(left, top, panelWidth, panelHeight, kPanel);
    if (!title) {
        painter.text(menu.title(menuContext), centre, top + 14.0F * u, 46.0F * u, kYellow, Align::Center);
    }

    float y = top + head + 15.0F * u;
    for (const auto& line : lines) {
        const std::uint32_t color = line.selected ? kYellow : !line.enabled ? kGrey : kWhite;
        if (line.selected) {
            overlay.rect(left + 8.0F * u, y - 2.0F * u, panelWidth - 16.0F * u, row - 2.0F * u,
                         rgba(255, 214, 40, 45));
        }
        const float pad = 32.0F * u;
        const float inner = panelWidth - pad * 2.0F;
        const float text = y + (row - size) / 2.0F - 3.0F * u;
        if (title) {
            painter.text(line.label, centre, text, painter.fit(line.label, size, inner), color, Align::Center);
        } else {
            const float mark = line.checked ? 26.0F * u : 0.0F;
            if (line.checked) {
                overlay.rect(left + pad, y + row / 2.0F - 9.0F * u, 14.0F * u, 14.0F * u, kGreen);
            }
            const float room = inner - mark - (line.value.empty() ? 0.0F : painter.width(line.value, size) + 24.0F * u);
            painter.text(line.label, left + pad + mark, text, painter.fit(line.label, size, room),
                         line.checked && !line.selected ? kGreen : color);
            painter.text(line.value, left + panelWidth - pad, text, size, color, Align::Right);
        }
        y += row;
    }
    if (menu.screen() == Screen::Results && context.session.bestImproved()) {
        painter.text(painter.own(Ui::NewBest), centre, top + panelHeight + 8.0F * u, 38.0F * u, kGreen,
                     Align::Center);
    }
    if (!notice.empty()) {
        painter.text(notice, centre, std::max(0.0F, context.height - 46.0F * u), 30.0F * u, kGreen, Align::Center);
    }
}

void drawLoading(render::Overlay& overlay, const render::Font& font, std::string_view text, float width,
                 float height) {
    overlay.rect(0, 0, width, height, rgba(0, 0, 0));
    overlay.text(font, text, width / 2.0F, height / 2.0F - 24.0F, std::max(30.0F, height / 18.0F), kYellow,
                 Align::Center);
}

}  // namespace garfield::app
