#pragma once

#include <stdexcept>

namespace garfield::core {

// Eingabedaten entsprechen nicht dem erwarteten Format.
class FormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

}  // namespace garfield::core
