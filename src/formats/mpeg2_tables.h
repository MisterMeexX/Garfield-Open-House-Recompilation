#pragma once

// Tabellen aus ISO/IEC 13818-2 (Anhang B und Abschnitt 7) und ein einfacher Nachschlage-Decoder für
// ihre Codes variabler Länge.

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

namespace garfield::formats::mpeg2 {

struct Code {
    std::string_view bits;
    int value;
};

// Direkte Tabelle über die längste Codelänge. Der Konstruktor lehnt Codes ab, die einander
// überdecken, damit ein Tippfehler in einer Tabelle sofort auffällt.
class Vlc {
public:
    explicit Vlc(std::initializer_list<Code> codes);

    int bits() const { return bits_; }
    // `window` sind die nächsten bits() Bits. Liefert Wert und Länge; Länge 0 bei ungültigem Code.
    std::pair<int, int> find(std::uint32_t window) const {
        const auto& entry = table_[window];
        return {entry.value, entry.length};
    }

private:
    struct Entry {
        std::int16_t value = 0;
        std::int16_t length = 0;
    };

    int bits_ = 0;
    std::vector<Entry> table_;
};

// Werte der Koeffiziententabellen: Lauf * 64 + Betrag, dazu Ende und Escape.
inline constexpr int kEndOfBlock = -1;
inline constexpr int kEscape = -2;

// Merkmale einer macroblock_type-Angabe.
inline constexpr int kQuant = 16;
inline constexpr int kForward = 8;
inline constexpr int kBackward = 4;
inline constexpr int kPattern = 2;
inline constexpr int kIntra = 1;

// Werte der Adresszuwachs-Tabelle.
inline constexpr int kAddressEscape = 34;

struct Tables {
    Vlc increment;
    Vlc typeI;
    Vlc typeP;
    Vlc typeB;
    Vlc pattern;
    Vlc motion;  // Betrag; das Vorzeichen folgt
    Vlc dcLuma;
    Vlc dcChroma;
    Vlc coefficientsZero;  // B-14
    Vlc coefficientsOne;   // B-15
};

const Tables& tables();

extern const std::array<std::uint8_t, 64> kZigZag;
extern const std::array<std::uint8_t, 64> kAlternate;
extern const std::array<std::uint8_t, 64> kDefaultIntra;
extern const std::array<int, 32> kNonLinearScale;

}  // namespace garfield::formats::mpeg2
