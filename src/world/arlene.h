#pragma once

// Arlenes Blumen, nach dem Originalprogramm (Zustandsmaschine bei 0x3FE440): Sie will nacheinander
// die drei Narzissen, die vier Rosen und die fünf Orchideen und gibt dann die Tomatensoße.

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace garfield::world {

class ArleneQuest {
public:
    static constexpr int kStages = 3;

    // Namen der Blumen, die gerade verlangt werden; leer, wenn alle abgegeben sind.
    std::vector<std::string> wanted() const;
    // Nimmt die Blumen der Stufe ab, wenn `holds` für jede wahr ist.
    bool handOver(const std::function<bool(std::string_view)>& holds);
    // Hat Arlene diese Blume schon bekommen?
    bool hasReceived(std::string_view flower) const;

    int stage() const { return stage_; }
    void setStage(int stage);
    bool done() const { return stage_ == kStages; }

private:
    int stage_ = 0;
};

}  // namespace garfield::world
