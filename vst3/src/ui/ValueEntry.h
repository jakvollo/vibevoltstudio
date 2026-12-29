#pragma once
// Typing an exact value: turns "250 ms", "1.2s", "440 Hz", "-6 dB" or "1/8" into a knob position by looking it up in the
// knob's own read-out, so every control accepts exactly the units it shows.
#include <optional>
#include <string>
#include <vector>

namespace VibeVolt::Ui {

// `readout[i]` is what the knob shows at i / (size - 1) of its travel. Returns 0..1, or nothing when the text does not fit the
// read-out (letters, or a time typed while the knob shows note values).
std::optional<double> normFromTypedValue(const std::vector<std::string>& readout, const std::string& typed);

} // namespace VibeVolt::Ui
