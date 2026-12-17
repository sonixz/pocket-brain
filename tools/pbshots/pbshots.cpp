// pbshots: draws every Pocket Habit screen to a PNG on a computer, with the reader's fonts.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   pbshots [--demo] <output folder> [en|fr|both] [scene,scene,...]
//
// One PNG per screen, and a contact sheet of all of them (or of the scenes named).
// --demo draws the screens for the project's public pages: the same code and the
// same made-up month, with a neutral set of habits to watch (see docs/brand.md).
//
// The screens are the same code the firmware runs (lib/pb_ui). The card is held in
// memory and filled with made-up data: nothing here is anybody's real record.
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "host_canvas.hpp"
#include "memory_note_store.hpp"
#include "pb/memory/habits.hpp"
#include "pb/ui/habit_app.hpp"

namespace {

using pb::memory::DayNote;
using pb::memory::HabitDef;
using pb::memory::LocalStamp;
using pb::memory::MemoryNoteStore;
using pb::ui::HabitApp;
using pb::ui::Lang;

constexpr int kW = pb::ui::kScreenWidth;
constexpr int kH = pb::ui::kScreenHeight;
constexpr LocalStamp kToday{2026, 12, 16, 14, 32};

// A small generator, so every run draws the same made-up month.
class Dice {
 public:
  explicit Dice(std::uint32_t seed) : state_(seed) {}
  int roll(int low, int high) {
    state_ = state_ * 1664525U + 1013904223U;
    return low + static_cast<int>((state_ >> 8) % static_cast<std::uint32_t>(high - low + 1));
  }
  bool chance(int percent) { return roll(1, 100) <= percent; }

 private:
  std::uint32_t state_;
};

LocalStamp day_before(const LocalStamp& day, int days, int hour, int minute) {
  LocalStamp s = pb::memory::stamp_from_day_number(
      pb::memory::day_number(day.year, day.month, day.day) - days);
  s.hour = hour;
  s.minute = minute;
  return s;
}

// Thirty made-up days before today.
void fill_month(MemoryNoteStore& card, const std::vector<HabitDef>& habits) {
  Dice dice(20261216);
  for (int back = 30; back >= 1; --back) {
    if (!dice.chance(12)) {
      pb::memory::CheckIn c;
      c.when = day_before(kToday, back, 7, dice.roll(20, 55));
      for (auto& g : c.gauges) {
        g = static_cast<std::uint8_t>(dice.roll(4, 9));
      }
      pb::memory::save_checkin(card, c);
    }
    DayNote note;
    note.when = day_before(kToday, back, 21, dice.roll(0, 40));
    note.sleep_hours = dice.roll(5, 9);
    note.pain_place = dice.chance(25) ? dice.roll(1, 5) : 0;
    note.pain = *note.pain_place > 0 ? dice.roll(2, 6) : 0;
    note.priority = dice.chance(80) ? "deepwork" : "exercise";
    note.kept = dice.chance(60) ? 2 : dice.roll(0, 1);
    note.day_rating = dice.roll(5, 9);
    note.evening_done = true;
    for (const HabitDef& h : habits) {
      if (back == 1 && h.key == "alcohol") {
        continue;  // left open, so the morning asks about the evening before
      }
      int value = 0;
      if (h.key == "deepwork") {
        value = dice.chance(75) ? 30 * dice.roll(1, 7) : 0;
        if (value > 0 && note.sessions.size() < 2) {
          note.sessions.push_back(
              pb::memory::Session{h.key, 9 * 60, std::min(value, 90), dice.chance(60) ? 3 : 2});
        }
      } else if (h.unit == pb::memory::HabitUnit::Minutes) {
        value = dice.chance(h.bad ? 55 : 60) ? 5 * dice.roll(2, 9) : 0;
      } else if (h.unit == pb::memory::HabitUnit::Count) {
        value = dice.chance(h.bad ? 30 : 70) ? dice.roll(1, h.bad ? 2 : 3) : 0;
      } else {
        value = dice.chance(65) ? 1 : 0;
      }
      if (value > 0 || dice.chance(70)) {
        note.set_value(h.key, value);  // some zeros are logged, some days say nothing
      }
    }
    pb::memory::save_day_note(card, note, habits);
  }
}

// The day so far: the morning routine was done, a few habits were logged.
void fill_today(MemoryNoteStore& card, const std::vector<HabitDef>& habits, bool late) {
  pb::memory::CheckIn c;
  c.when = LocalStamp{kToday.year, kToday.month, kToday.day, 7, 42};
  c.gauges = {7, 5, 8, 7, 6, 8};  // energy, sleep quality, mood, body, motivation, calm
  pb::memory::save_checkin(card, c);
  DayNote note;
  note.when = kToday;
  note.sleep_hours = 6;
  note.pain_place = 2;
  note.pain = 3;
  note.priority = "deepwork";
  note.set_value("deepwork", late ? 210 : 90);
  note.sessions.push_back(pb::memory::Session{"deepwork", 9 * 60 + 10, 90, 3});
  if (late) {
    note.sessions.push_back(pb::memory::Session{"deepwork", 14 * 60 + 50, 120, 2});
  }
  note.set_value("unwind", late ? 25 : 10);
  note.sessions.push_back(pb::memory::Session{"unwind", 11 * 60, 10, 0});
  note.set_value("reading", late ? 30 : 20);
  note.set_value("outside", 20);
  if (late) {
    note.set_value("connection", 1);
    note.set_value("junkfood", 1);
  }
  pb::memory::save_day_note(card, note, habits);
}

struct Scene {
  const char* name;
  LocalStamp now;
  // 0 no entries today, 1 the afternoon, 2 the evening.
  int day;
  // Good habits to keep (0 = the usual seven).
  int tiles;
  std::function<void(HabitApp&, const std::function<void(int, int)>&)> act;
};

// The public pages show a neutral list of habits to watch: one of the usual
// four is replaced by a habit of the user's own, which the configuration allows.
std::vector<HabitDef> habits_for(int tiles, Lang lang, bool demo) {
  std::vector<HabitDef> all = pb::memory::default_habits();
  if (demo) {
    for (HabitDef& h : all) {
      if (h.key == "herb") {
        h = HabitDef{"sweets", lang == Lang::Fr ? "Sucreries" : "Sweets",
                     pb::memory::HabitUnit::Count, true, 0};
      }
    }
  }
  if (tiles == 0) {
    return all;
  }
  std::vector<HabitDef> out;
  const std::vector<std::string> good4 = {"deepwork", "unwind", "exercise", "outside"};
  const std::vector<std::string> good6 = {"deepwork", "unwind",  "exercise",
                                          "outside",  "reading", "connection"};
  for (const HabitDef& h : all) {
    const auto& keep = tiles == 4 ? good4 : good6;
    if (h.bad || tiles == 8 || std::find(keep.begin(), keep.end(), h.key) != keep.end()) {
      out.push_back(h);
    }
  }
  if (tiles == 8) {
    out.insert(out.begin() + 3, HabitDef{"strength", "Strength", pb::memory::HabitUnit::YesNo});
  }
  return out;
}

const LocalStamp kMorning{2026, 12, 16, 7, 38};
const LocalStamp kEvening{2026, 12, 16, 21, 5};

std::vector<Scene> scenes() {
  using Tap = const std::function<void(int, int)>&;
  return {
      {"today", kToday, 1, 0, [](HabitApp&, Tap) {}},
      {"tiles4", kToday, 1, 4, [](HabitApp&, Tap) {}},
      {"tiles6", kToday, 1, 6, [](HabitApp&, Tap) {}},
      {"tiles8", kToday, 1, 8, [](HabitApp&, Tap) {}},
      {"morning", kMorning, 0, 0, [](HabitApp&, Tap) {}},
      {"evening", kEvening, 2, 0, [](HabitApp&, Tap) {}},
      {"undo", kToday, 1, 0, [](HabitApp&, Tap tap) { tap(420, 380); }},
      {"routine", kMorning, 0, 0, [](HabitApp& a, Tap) { a.show_routine(true, 0); }},
      {"question", kMorning, 0, 0, [](HabitApp& a, Tap) { a.show_routine(true, 2); }},
      {"painq", kMorning, 0, 0, [](HabitApp& a, Tap) { a.show_routine(true, 5); }},
      {"painlevel", kMorning, 0, 0,
       [](HabitApp& a, Tap tap) {
         a.show_routine(true, 5);
         tap(240, 356 + 2 * 58 + 20);
       }},
      {"lastnight", kMorning, 0, 0, [](HabitApp& a, Tap) { a.show_routine(true, 8); }},
      {"priority", kMorning, 0, 0, [](HabitApp& a, Tap) { a.show_routine(true, 9); }},
      {"summary", kMorning, 0, 0,
       [](HabitApp& a, Tap tap) {
         a.show_routine(true, 0);
         tap(240, 400);  // 7 hours
         for (int i = 0; i < 4; ++i) {
           tap(150 + (i % 2) * 91, 500);  // 7 or 8 out of 10
         }
         tap(240, 356 + 2 * 58 + 20);  // back
         tap(330, 400);                // 4 out of 10
         tap(240, 500);                // calm 8
         tap(150, 500);                // motivation 7
         tap(150, 400);                // one drink the evening before
         tap(240, 376);                // the first habit as the priority
       }},
      {"kept", kEvening, 2, 0, [](HabitApp& a, Tap) { a.show_routine(false, 0); }},
      {"eveningq", kEvening, 2, 0, [](HabitApp& a, Tap) { a.show_routine(false, 2); }},
      {"eveningyn", kEvening, 2, 0, [](HabitApp& a, Tap) { a.show_routine(false, 3); }},
      {"minutes", kToday, 1, 0,
       [](HabitApp& a, Tap tap) {
         a.show_sheet("deepwork");
         tap(180, 620);
         tap(290, 620);
       }},
      {"break", kToday, 1, 0, [](HabitApp& a, Tap) { a.show_sheet("unwind"); }},
      {"scroll", kToday, 1, 0,
       [](HabitApp& a, Tap tap) {
         a.show_sheet("scrolling");
         tap(180, 620);
       }},
      {"timer", LocalStamp{2026, 12, 16, 15, 19}, 3, 0, [](HabitApp&, Tap tap) { tap(350, 300); }},
      {"timer-today", LocalStamp{2026, 12, 16, 15, 19}, 3, 0, [](HabitApp&, Tap) {}},
      {"unwind", LocalStamp{2026, 12, 16, 15, 4}, 4, 0, [](HabitApp&, Tap tap) { tap(100, 380); }},
      {"rate", LocalStamp{2026, 12, 16, 15, 19}, 3, 0,
       [](HabitApp&, Tap tap) {
         tap(350, 300);
         tap(240, 670);
       }},
      {"checkin", kToday, 1, 0,
       [](HabitApp& a, Tap tap) {
         a.show_checkin();
         tap(16 + 6 * 45 + 20, 86 + 40);
         tap(16 + 5 * 45 + 20, 86 + 94 + 40);
         tap(16 + 7 * 45 + 20, 86 + 2 * 94 + 40);
       }},
      {"trends-7", kToday, 1, 0, [](HabitApp& a, Tap) { a.show_trends(7); }},
      {"trends-30", kToday, 1, 0, [](HabitApp& a, Tap) { a.show_trends(30); }},
      {"trends-90", kToday, 1, 0, [](HabitApp& a, Tap) { a.show_trends(90); }},
      {"noclock", LocalStamp{}, 1, 0, [](HabitApp&, Tap) {}},
  };
}

void blit(std::vector<std::uint8_t>& sheet, int sheet_w, const std::vector<std::uint8_t>& ink,
          int x0, int y0) {
  for (int y = 0; y < kH; ++y) {
    for (int x = 0; x < kW; ++x) {
      sheet[static_cast<std::size_t>((y0 + y) * sheet_w + x0 + x)] =
          ink[static_cast<std::size_t>(y * kW + x)];
    }
  }
}

int run(const std::string& out_dir, Lang lang, const char* lang_name, const std::string& only,
        bool demo) {
  namespace fs = std::filesystem;
  const fs::path folder = fs::path(out_dir) / lang_name;
  std::error_code ec;
  fs::create_directories(folder, ec);
  std::vector<Scene> all;
  for (const Scene& scene : scenes()) {
    if (only.empty() ||
        ("," + only + ",").find("," + std::string(scene.name) + ",") != std::string::npos) {
      all.push_back(scene);
    }
  }
  const bool with_loading = only.empty();
  const int kColumns = only.empty() ? 6 : std::min(3, static_cast<int>(all.size()));
  constexpr int kGap = 24;
  const int rows =
      (static_cast<int>(all.size()) + (with_loading ? 1 : 0) + kColumns - 1) / kColumns;
  const int sheet_w = kColumns * (kW + kGap) + kGap;
  const int sheet_h = rows * (kH + kGap) + kGap;
  std::vector<std::uint8_t> sheet(static_cast<std::size_t>(sheet_w * sheet_h), 0);
  std::vector<std::string> missing;
  int index = 0;
  const auto keep = [&](const char* name, pbshots::HostCanvas& canvas) {
    const std::vector<std::uint8_t> ink = canvas.one_bit();
    pbshots::write_png((folder / (std::string(name) + ".png")).string(), ink, kW, kH);
    blit(sheet, sheet_w, ink, kGap + (index % kColumns) * (kW + kGap),
         kGap + (index / kColumns) * (kH + kGap));
    ++index;
    missing.insert(missing.end(), canvas.missing.begin(), canvas.missing.end());
  };

  if (with_loading) {
    pbshots::HostCanvas canvas;
    HabitApp::draw_loading(canvas, lang);
    keep("loading", canvas);
  }
  for (const Scene& scene : all) {
    MemoryNoteStore card;
    const std::vector<HabitDef> habits = habits_for(scene.tiles, lang, demo);
    if (scene.tiles != 0 || demo) {
      pb::memory::save_habit_config(
          [&card](std::string_view p, std::string_view c) { return card.create(p, c); }, habits,
          LocalStamp{2026, 11, 1, 8, 0});
    }
    fill_month(card, habits);
    if (scene.day >= 1) {
      fill_today(card, habits, scene.day == 2);
    }
    if (scene.day >= 3) {
      // A session is running: deep work since 14:32, or a ten-minute break since 15:00.
      DayNote note = *pb::memory::load_day_note(card, kToday);
      note.running = scene.day == 3 ? pb::memory::RunningSession{"deepwork", kToday, 0}
                                    : pb::memory::RunningSession{
                                          "unwind", LocalStamp{2026, 12, 16, 15, 0}, 10};
      pb::memory::save_day_note(card, note, habits);
    }
    HabitApp app(card, card);
    app.set_language(lang);
    const std::optional<LocalStamp> now =
        scene.now.year == 0 ? std::nullopt : std::optional<LocalStamp>(scene.now);
    app.open(now);
    pbshots::HostCanvas scratch;
    app.draw(scratch);
    const std::function<void(int, int)> tap = [&](int x, int y) {
      pbshots::HostCanvas between;
      app.draw(between);  // a tap lands on what is on the screen
      app.tap(x, y, now);
    };
    scene.act(app, tap);
    pbshots::HostCanvas canvas;
    app.draw(canvas);
    keep(scene.name, canvas);
  }
  pbshots::write_png(
      (fs::path(out_dir) / (std::string(only.empty() ? "all-" : "some-") + lang_name + ".png"))
          .string(),
      sheet, sheet_w, sheet_h);
  std::sort(missing.begin(), missing.end());
  missing.erase(std::unique(missing.begin(), missing.end()), missing.end());
  std::printf("%s: %d screens in %s\n", lang_name, index, folder.string().c_str());
  for (const std::string& glyph : missing) {
    std::printf("  missing in a font: \"%s\"\n", glyph.c_str());
  }
  return missing.empty() ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args;
  bool demo = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--demo") {
      demo = true;
    } else {
      args.emplace_back(argv[i]);
    }
  }
  if (args.empty()) {
    std::fprintf(stderr,
                 "usage: pbshots [--demo] <output folder> [en|fr|both] [scene,scene,...]\n");
    return 2;
  }
  const std::string lang = args.size() > 1 ? args[1] : "both";
  const std::string only = args.size() > 2 ? args[2] : "";
  std::printf("%s", pbshots::font_report().c_str());
  int status = 0;
  if (lang != "fr") {
    status |= run(args[0], Lang::En, "en", only, demo);
  }
  if (lang != "en") {
    status |= run(args[0], Lang::Fr, "fr", only, demo);
  }
  return status;
}
