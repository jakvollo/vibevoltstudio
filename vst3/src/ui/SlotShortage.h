#pragma once
// What a preset could not get when macro, LFO or envelope slots ran out, and who holds those slots.
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace VibeVolt::Ui {
struct SlotShortage {
  int macros = 0, lfos = 0, envs = 0;  // missing slots of each kind
  std::map<std::string, int> holders;  // owner id -> how many slots of the lacking kinds it holds

  // nameOf turns an owner id into the name shown on screen.
  template <class NameOf> std::string text(bool polish, NameOf nameOf) const {
    std::string need;
    const auto add = [&](int n, const char* pl, const char* en) {
      if (n <= 0) return;
      if (!need.empty()) need += polish ? " i " : " and ";
      need += std::to_string(n);
      if (polish) need += std::string(n == 1 ? " slotu " : " slotów ") + pl;
      else need += std::string(" ") + en + (n == 1 ? " slot" : " slots");
    };
    add(macros, "makr", "macro");
    add(lfos, "LFO", "LFO");
    add(envs, "ENV", "envelope");
    if (need.empty())  // a preset with slot numbers that do not exist
      return polish ? "Tego presetu nie da się wczytać: błędne numery slotów."
                    : "This preset cannot load: its slot numbers are invalid.";

    std::vector<std::pair<std::string, int>> top(holders.begin(), holders.end());
    std::stable_sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::string who;
    for (size_t i = 0; i < top.size() && i < 3; ++i)
      who += (i ? ", " : "") + nameOf(top[i].first) + " " + std::to_string(top[i].second);
    if (top.size() > 3) who += ", ...";

    std::string out = (polish ? "Brakuje " : "Short by ") + need + ".";
    if (!who.empty()) out += (polish ? " Zajmują: " : " Held by: ") + who + ".";
    return out;
  }
};
}  // namespace VibeVolt::Ui
