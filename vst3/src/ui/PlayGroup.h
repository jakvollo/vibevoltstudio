#pragma once
// PLAY buttons picked together in MULTI mode. Kept apart from the knob selection on purpose:
// macros, velocity, the mod wheel and randomisation never see them.
#include <algorithm>
#include <string>
#include <vector>

namespace VibeVolt::Ui {
struct PlayGroup {
  std::vector<std::string> ids;  // instrument ids

  // "mix.seq.d808" -> "d808"; empty for any other control.
  static std::string instrumentOf(const std::string& hitId) {
    return hitId.starts_with("mix.seq.") ? hitId.substr(8) : std::string();
  }
  bool has(const std::string& id) const { return std::find(ids.begin(), ids.end(), id) != ids.end(); }
  void add(const std::string& id) {
    if (!has(id)) ids.push_back(id);
  }
  void clear() { ids.clear(); }

  // A click on PLAY in MULTI mode: a new one joins, Shift takes one out, a chosen one starts or stops
  // them all. True means the whole group should act.
  bool click(const std::string& id, bool shift) {
    if (!has(id)) add(id);
    else if (shift) std::erase(ids, id);
    else return true;
    return false;
  }
};
}  // namespace VibeVolt::Ui
