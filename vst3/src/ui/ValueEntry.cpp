#include "ValueEntry.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace VibeVolt::Ui {
namespace {

std::string clean(const std::string& s) {
  std::string out;
  for (unsigned char c : s) {
    if (std::isspace(c)) continue;
    out += c == ',' ? '.' : static_cast<char>(std::tolower(c));
  }
  return out;
}

struct Quantity {
  double value = 0.0;
  std::string unit; // "s", "hz", "db", "%" or whatever follows the number
  bool ok = false;
};

Quantity parse(const std::string& cleaned) {
  Quantity q;
  if (cleaned.rfind("-inf", 0) == 0) return {-120.0, "db", true};
  const char* begin = cleaned.c_str();
  char* end = nullptr;
  q.value = std::strtod(begin, &end);
  if (end == begin || !std::isfinite(q.value)) return q;
  q.unit = end;
  if (!q.unit.empty() && q.unit[0] == '/') return q; // note value, compared as text
  if (q.unit == "ms") { q.value /= 1000.0; q.unit = "s"; }
  else if (q.unit == "khz" || q.unit == "k") { q.value *= 1000.0; q.unit = "hz"; }
  q.ok = true;
  return q;
}

} // namespace

std::optional<double> normFromTypedValue(const std::vector<std::string>& readout, const std::string& typed) {
  const std::string text = clean(typed);
  if (text.empty() || readout.size() < 2) return std::nullopt;
  const double last = static_cast<double>(readout.size() - 1);

  // Exactly what the knob can show (note values, OFF, L50...): the middle of the matching stretch.
  size_t first = readout.size(), final = 0;
  std::vector<Quantity> table;
  table.reserve(readout.size());
  for (size_t i = 0; i < readout.size(); ++i) {
    const std::string shown = clean(readout[i]);
    if (shown == text) {
      first = std::min(first, i);
      final = i;
    }
    table.push_back(parse(shown));
  }

  Quantity want = parse(text);
  if (want.ok && want.unit == "%") {
    const bool shownInPercent = std::any_of(table.begin(), table.end(), [](const auto& q) { return q.ok && q.unit == "%"; });
    if (!shownInPercent) return std::clamp(want.value / 100.0, 0.0, 1.0);
  }
  std::string unit;
  for (const auto& q : table)
    if (q.ok && !q.unit.empty()) { unit = q.unit; break; }
  if (want.ok && want.unit.empty() && !unit.empty()) {
    want.unit = unit;
    if (unit == "s") want.value /= 1000.0; // a bare number on a time knob means milliseconds
  }

  // Interpolate between the two read-outs around the wanted value; outside the range stop at the nearer end.
  double bestDist = 1e300, best = -1.0, bestFirst = -1.0; // a rounded read-out repeats: aim for the middle
  int prev = -1;
  for (size_t i = 0; want.ok && i < table.size(); ++i) {
    if (!table[i].ok || table[i].unit != want.unit) {
      if (!(table[i].ok && table[i].value == 0.0)) continue; // "0" may be shown without its unit
    }
    const double v = table[i].value;
    const double dist = std::abs(v - want.value);
    if (dist < bestDist - 1e-9) {
      bestDist = dist;
      bestFirst = static_cast<double>(i) / last;
      best = bestFirst;
    } else if (dist < 1e-9) {
      best = (bestFirst + static_cast<double>(i) / last) * 0.5;
    }
    if (prev >= 0) {
      const double a = table[static_cast<size_t>(prev)].value;
      if ((a < want.value && want.value < v) || (v < want.value && want.value < a)) {
        return (static_cast<double>(prev) + (want.value - a) / (v - a) * static_cast<double>(i - static_cast<size_t>(prev))) / last;
      }
    }
    prev = static_cast<int>(i);
  }
  if (first < readout.size()) return static_cast<double>(first + final) * 0.5 / last;
  if (best < 0.0) return std::nullopt;
  return best;
}

} // namespace VibeVolt::Ui
