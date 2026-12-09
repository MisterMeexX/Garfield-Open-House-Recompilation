#include <exception>

#include "test_framework.h"

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // auch bei einem Absturz sichtbar
    for (const auto& testCase : test::cases()) {
        const int before = test::failures();
        try {
            testCase.run();
        } catch (const std::exception& error) {
            std::printf("  unerwartete Ausnahme: %s\n", error.what());
            ++test::failures();
        }
        std::printf("%s %s\n", test::failures() == before ? "ok  " : "FAIL", testCase.name);
    }
    std::printf("%zu Tests, %d Fehler\n", test::cases().size(), test::failures());
    return test::failures() == 0 && !test::cases().empty() ? 0 : 1;
}
