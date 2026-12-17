// Host tests for pb_ui: the Pocket Habit screens driven by taps, with a card held in memory.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>
#include <vector>

#include "memory_note_store.hpp"
#include "pb/memory/habits.hpp"
#include "pb/ui/habit_app.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* expression, const char* file, int line) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
  }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

using pb::memory::DayNote;
using pb::memory::HabitHistory;
using pb::memory::LocalStamp;
using pb::memory::MemoryNoteStore;
using pb::ui::HabitApp;
using Screen = pb::ui::HabitApp::Screen;

// Records what was written on the screen; every character is 8 pixels wide.
class TextCanvas : public pb::ui::Canvas {
 public:
  void fill_rect(int, int, int, int, pb::ui::Shade) override {}
  void fill_round_rect(int, int, int, int, int, pb::ui::Shade) override {}
  void frame(int, int, int, int, int, int) override {}
  void fill_polygon(const int*, const int*, int, pb::ui::Shade) override {}
  void text(pb::ui::Font, int, int, const char* utf8, pb::ui::Shade) override {
    lines.emplace_back(utf8);
  }
  int text_width(pb::ui::Font, const char* utf8) override {
    int count = 0;
    for (const char* c = utf8; *c != 0; ++c) {
      count += (static_cast<unsigned char>(*c) & 0xC0U) != 0x80U ? 1 : 0;
    }
    return count * 8;
  }
  std::vector<std::string> lines;
};

const LocalStamp kDay{2026, 12, 16, 0, 0};  // a Wednesday

LocalStamp at(int hour, int minute, int day = 16) {
  return LocalStamp{2026, 12, day, hour, minute};
}

// A card, the screens on it, and a finger.
struct Rig {
  MemoryNoteStore card;
  HabitApp app{card, card};
  LocalStamp now = at(14, 32);

  void open() { app.open(now); }
  // What is on the screen now.
  std::vector<std::string> screen() {
    TextCanvas canvas;
    app.draw(canvas);
    return canvas.lines;
  }
  // Wrapped text is drawn line by line: the lines are read as one text.
  bool sees(const std::string& text) {
    std::string all;
    for (const std::string& line : screen()) {
      all += line;
      all += ' ';
    }
    return all.find(text) != std::string::npos;
  }
  // A tap lands on what was drawn last.
  bool tap(int x, int y) {
    screen();
    return app.tap(x, y, now);
  }
  std::string day_note(int day = 16) {
    const auto found = card.files.find(pb::memory::day_note_path(at(0, 0, day)));
    return found == card.files.end() ? std::string() : found->second;
  }
  DayNote note(int day = 16) {
    return pb::memory::parse_day_note(day_note(day)).value_or(DayNote{});
  }
  HabitHistory history(int days = 2) { return pb::memory::build_history(card, now, days, false); }
  std::size_t checkins() {
    std::size_t count = 0;
    for (const auto& [path, text] : card.files) {
      count += pb::memory::parse_checkin(text).has_value() ? 1U : 0U;
    }
    return count;
  }
};

// Where things are on the Today page with the seven usual good habits.
constexpr int kTileRow1 = 380;  // Break, Exercise
constexpr int kTileRow2 = 460;  // Time outside, Reading
constexpr int kTileRow3 = 540;  // Family, Social
constexpr int kBadRow = 640;
constexpr int kButtonLeft = 200;   // the button of a left tile
constexpr int kButtonRight = 420;  // the button of a right tile
constexpr int kBodyLeft = 100;

std::size_t habit_index(const HabitHistory& h, const std::string& key) {
  for (std::size_t i = 0; i < h.habits.size(); ++i) {
    if (h.habits[i].key == key) {
      return i;
    }
  }
  return 0;
}

// One tap logs, one tap undoes, and the note is back to what it was.
void test_one_tap_and_undo() {
  Rig rig;
  DayNote before;
  before.when = rig.now;
  before.set_value("deepwork", 60);
  CHECK(pb::memory::save_day_note(rig.card, before, pb::memory::default_habits()).ok);
  const std::string original = rig.day_note();
  rig.open();
  CHECK(rig.app.screen() == Screen::Today && rig.sees("Good habits") && rig.sees("Bad habits"));
  CHECK(rig.sees("Tap a tile to log"));

  CHECK(rig.tap(kButtonRight, kTileRow1));  // Exercise +10
  CHECK(rig.app.value_today("exercise") == 10 && *rig.note().value("exercise") == 10);
  CHECK(rig.sees("Exercise +10 min") && rig.sees("Undo"));
  CHECK(rig.tap(kButtonRight, kTileRow1));
  CHECK(rig.app.value_today("exercise") == 20);
  CHECK(rig.tap(400, 700));  // Undo: the entry before it is shown, with its own Undo
  CHECK(rig.app.value_today("exercise") == 10 && rig.sees("Exercise +10 min") && rig.sees("Undo"));
  CHECK(rig.tap(kButtonRight, kTileRow2));  // Reading +10: the bar shows the newest entry
  CHECK(rig.sees("Reading +10 min"));
  CHECK(rig.tap(400, 700) && rig.tap(400, 700));
  CHECK(rig.app.value_today("exercise") == 0 && rig.note().value("exercise") == nullptr);
  CHECK(rig.sees("Removed: Exercise +10 min") && !rig.sees("Undo"));
  CHECK(rig.day_note() == original);  // nothing left of the three entries
  // Later in the day the note only differs by the time it was last written.
  rig.now = at(15, 0);
  CHECK(rig.tap(kButtonRight, kTileRow1) && rig.tap(400, 700));
  CHECK(rig.day_note() != original && rig.note().values == before.values &&
        rig.note().when.hour == 15);
  rig.now = at(14, 32);
  rig.open();

  // A count adds one; a yes/no is done, and a second tap takes it back.
  CHECK(rig.tap(kButtonRight, kTileRow3) && rig.tap(kButtonRight, kTileRow3));
  CHECK(rig.app.value_today("connection") == 2);
  CHECK(rig.tap(kButtonLeft, kTileRow3) && rig.app.value_today("family") == 1);
  CHECK(rig.tap(kButtonLeft, kTileRow3) && rig.app.value_today("family") == 0);
  // A bad habit works the same way.
  CHECK(rig.tap(100, kBadRow) && rig.app.value_today("alcohol") == 1);
  CHECK(rig.tap(440, kBadRow) && rig.app.value_today("scrolling") == 10);
  // The wide tile adds 30 minutes of deep work.
  CHECK(rig.tap(430, 300) && rig.app.value_today("deepwork") == 90);

  // The body of a minutes tile opens the sheet with other amounts.
  CHECK(rig.tap(kBodyLeft, kTileRow1) && rig.app.sheet_open() &&
        rig.sees("Start a session") == false);
  CHECK(rig.sees("10 min") && rig.sees("or add time already done"));
  CHECK(rig.tap(180, 620) && rig.tap(72, 620) && rig.sees("+20 min"));  // +15 then +5
  CHECK(rig.tap(300, 750) && !rig.app.sheet_open());
  CHECK(rig.app.value_today("unwind") == 20 && *rig.note().value("unwind") == 20);
  // A tap outside the sheet closes it without saving.
  CHECK(rig.tap(kBodyLeft, kTileRow2) && rig.app.sheet_open());
  CHECK(rig.tap(240, 100) && !rig.app.sheet_open() && rig.app.value_today("outside") == 0);
}

// The morning routine by taps alone; the answers land in the notes.
void test_morning_routine() {
  Rig rig;
  rig.now = at(7, 38);
  rig.open();
  CHECK(rig.sees("Good morning!") && rig.sees("Morning routine") && rig.sees("Quick"));
  CHECK(rig.tap(250, 180) && rig.app.screen() == Screen::Routine);
  CHECK(rig.sees("How many hours did you sleep?") && rig.sees("1/11"));
  rig.tap(240, 400);  // 7 hours
  CHECK(rig.sees("How well did you sleep?"));
  rig.tap(149, 508);  // sleep 7
  rig.tap(240, 508);  // energy 8
  rig.tap(149, 508);  // mood 7
  rig.tap(58, 508);   // body 6
  CHECK(rig.sees("Does anything hurt?"));
  rig.tap(240, 356 + 2 * 58 + 25);  // back
  CHECK(rig.sees("How strong is the pain?") && rig.sees("Where: Back") && rig.sees("7/12"));
  rig.tap(331, 400);  // 4
  rig.tap(240, 508);  // calm 8
  rig.tap(149, 508);  // motivation 7
  CHECK(rig.sees("Did you drink alcohol last night?"));
  rig.tap(16 + 2 * 91 + 42, 400);  // 2
  CHECK(rig.sees("Any spice last night?"));
  rig.tap(58, 400);  // No
  CHECK(rig.sees("What is your priority today?") && rig.sees("No priority"));
  rig.tap(240, 356 + 20);  // Deep work
  CHECK(rig.app.summary_shown() && rig.sees("Have a good day!") && rig.sees("Back"));
  // A line of the summary goes back to its question; the answer can be changed.
  rig.tap(240, 188 + 22);  // the first line: hours
  CHECK(rig.sees("How many hours did you sleep?"));
  rig.tap(331, 400);  // 8 hours instead
  rig.tap(356, 754);  // Finish: straight back to the summary
  CHECK(rig.app.summary_shown() && rig.sees("8 h"));
  CHECK(rig.checkins() == 0 && rig.day_note().empty());  // nothing is written before Save
  rig.tap(240, 750);                                     // Save
  CHECK(rig.app.screen() == Screen::Today && rig.sees("Morning routine saved"));

  CHECK(rig.checkins() == 1);
  const HabitHistory h = rig.history();
  const auto& today = h.days[1];
  // Stored under the RC4 keys: energy, recovery (sleep), mood, comfort (body), motivation, calm.
  CHECK(today.gauges[0] == 8.0 && today.gauges[1] == 7.0 && today.gauges[2] == 7.0 &&
        today.gauges[3] == 6.0 && today.gauges[4] == 7.0 && today.gauges[5] == 8.0);
  CHECK(today.readiness == 69);
  const DayNote note = rig.note();
  CHECK(note.sleep_hours == 8 && note.pain_place == 2 && note.pain == 4 &&
        note.priority == "deepwork" && !note.evening_done);
  // The evening before: two drinks, and a zero that was asked for and answered.
  const DayNote before = rig.note(15);
  CHECK(before.value("alcohol") != nullptr && *before.value("alcohol") == 2);
  CHECK(before.value("herb") != nullptr && *before.value("herb") == 0);
  CHECK(h.days[0].habits[habit_index(h, "herb")].has_value() &&
        !h.days[0].habits[habit_index(h, "junkfood")].has_value());
  // The page now shows the day: readiness, the priority, the pain.
  CHECK(rig.sees("69") && rig.sees("priority") && rig.sees("Pain: back 4/10"));
  CHECK(!rig.sees("Good morning!"));
}

// Skipping everything writes nothing but the fact that nothing was said.
void test_routine_skipped() {
  Rig rig;
  rig.now = at(7, 38);
  rig.open();
  rig.tap(250, 180);
  rig.tap(356, 754);  // Finish at the first question
  CHECK(rig.app.summary_shown());
  rig.tap(240, 750);
  CHECK(rig.app.screen() == Screen::Today && rig.checkins() == 0);
  const DayNote note = rig.note();
  CHECK(!note.sleep_hours && !note.pain_place && note.priority.empty() && note.values.empty());
  // Back from the first question leaves the routine.
  rig.tap(250, 180);
  CHECK(rig.app.back(rig.now) && rig.app.screen() == Screen::Today);
}

// The evening routine: the priority, the day, then only what was not logged.
void test_evening_routine() {
  Rig rig;
  rig.now = at(7, 40);
  rig.open();
  rig.tap(250, 180);
  rig.tap(240, 400);  // 7 hours
  for (int i = 0; i < 4; ++i) {
    rig.tap(149, 508);  // 7
  }
  rig.tap(240, 356 + 25);  // no pain
  rig.tap(149, 508);
  rig.tap(149, 508);
  rig.tap(58, 400);                 // no alcohol last night
  rig.tap(58, 400);                 // no spice
  rig.tap(240, 356 + 2 * 52 + 20);  // priority: Exercise
  rig.tap(240, 750);
  CHECK(rig.note().priority == "exercise" && rig.note().pain == 0);

  rig.now = at(12, 10);
  rig.tap(kButtonRight, kTileRow1);  // Exercise +10
  rig.tap(100, kBadRow);             // one drink
  CHECK(!rig.sees("Evening routine"));
  rig.now = at(21, 5);
  CHECK(rig.app.tick(rig.now) == false && rig.sees("Evening routine"));
  rig.tap(130, 190);
  CHECK(rig.app.screen() == Screen::Routine);
  CHECK(rig.sees("Your priority was Exercise. Did you keep it?") &&
        rig.sees("Logged today: 10 min."));
  rig.tap(240, 356 + 96 + 40);  // Partly
  CHECK(rig.sees("How satisfied are you with your day?"));
  rig.tap(240, 508);  // 8
  // Exercise and alcohol were logged: they are not asked again.
  CHECK(rig.sees("Any deep work today?"));
  rig.tap(16 + 152 + 72, 356 + 48);  // +15 min
  CHECK(rig.sees("Did you take a real break today?"));
  rig.tap(88, 356 + 48);  // No
  CHECK(rig.sees("Did you spend time outside today?"));
  rig.tap(124, 754);  // Skip
  CHECK(rig.sees("Did you spend the time you wanted with your family?"));
  rig.tap(126, 420);  // Yes
  CHECK(rig.sees("Any good moment with someone today?"));
  rig.tap(16 + 91 + 42, 400);  // 1
  CHECK(rig.sees("Any spice today?"));
  rig.tap(58, 400);  // No
  CHECK(rig.sees("Any junk food today?"));
  rig.tap(58, 400);  // No
  CHECK(rig.sees("How long did you scroll today?"));
  rig.tap(16 + 2 * 152 + 72, 356 + 48);  // +30 min
  CHECK(rig.app.summary_shown() && rig.sees("Good night!") && rig.sees("Partly"));
  rig.tap(240, 750);
  CHECK(rig.sees("Evening routine saved"));

  const DayNote note = rig.note();
  CHECK(note.kept == 1 && note.day_rating == 8 && note.evening_done);
  CHECK(*note.value("deepwork") == 15 && *note.value("exercise") == 10 &&
        *note.value("family") == 1 && *note.value("connection") == 1 &&
        *note.value("scrolling") == 30 && *note.value("alcohol") == 1);
  // "No" is a logged zero; a skipped question leaves nothing.
  CHECK(note.value("unwind") != nullptr && *note.value("unwind") == 0);
  CHECK(note.value("herb") != nullptr && *note.value("herb") == 0);
  CHECK(note.value("outside") == nullptr && note.value("reading") == nullptr);
  const HabitHistory h = rig.history(1);
  CHECK(h.days[0].habits[habit_index(h, "unwind")].has_value() &&
        !h.days[0].habits[habit_index(h, "outside")].has_value());
  // The routine is done: its button is gone.
  rig.tap(kButtonRight, kTileRow2);
  CHECK(!rig.sees("Evening routine") && rig.sees("Reading +10 min"));
}

// A timed session: two taps to start, the minutes on the screen, an answer at the end.
void test_sessions() {
  Rig rig;
  rig.now = at(9, 10);
  rig.open();
  CHECK(rig.tap(350, 300) && rig.app.screen() == Screen::Focus);  // the start button of Deep work
  CHECK(rig.sees("since 09:10") && rig.sees("0 min") && rig.sees("One thing at a time."));
  CHECK(rig.note().running && rig.note().running->habit == "deepwork");
  CHECK(!rig.app.tick(rig.now));
  rig.now = at(9, 57);
  CHECK(rig.app.tick(rig.now) && rig.sees("47 min"));
  // Leaving the screen keeps it running; the tile shows it and leads back.
  CHECK(rig.tap(356, 754) && rig.app.screen() == Screen::Today && rig.sees("47 min"));
  CHECK(rig.tap(430, 300) && rig.app.screen() == Screen::Focus);
  // Another habit cannot start a second timer.
  rig.app.back(rig.now);
  CHECK(rig.tap(kBodyLeft, kTileRow1) && rig.sees("A session is already running: Deep work."));
  rig.tap(240, 100);
  rig.tap(350, 300);
  rig.now = at(10, 0);
  CHECK(rig.tap(240, 670) && rig.app.screen() == Screen::Rate);  // End the session
  CHECK(rig.sees("Deep work · 50 min") && rig.sees("Are you satisfied with this session?"));
  // The minutes are on the card before the question is answered.
  CHECK(!rig.note().running && *rig.note().value("deepwork") == 50 &&
        rig.note().sessions[0].satisfaction == 0);
  CHECK(rig.tap(240, 410) && rig.app.screen() == Screen::Today);  // Yes, I moved forward
  const DayNote note = rig.note();
  CHECK(!note.running && note.sessions.size() == 1 && note.sessions[0].habit == "deepwork" &&
        note.sessions[0].start == 9 * 60 + 10 && note.sessions[0].minutes == 50 &&
        note.sessions[0].satisfaction == 3 && *note.value("deepwork") == 50);
  CHECK(rig.sees("Deep work +50 min · satisfying"));
  // Undo takes the session away with its minutes.
  CHECK(rig.tap(400, 700) && rig.note().sessions.empty() &&
        rig.note().value("deepwork") == nullptr);

  // A break of ten minutes, from the sheet.
  rig.tap(kBodyLeft, kTileRow1);
  CHECK(rig.tap(90, 440) && rig.app.screen() == Screen::Focus && rig.sees("Think of nothing."));
  CHECK(rig.note().running->target == 10 && rig.sees("0 of 10 min"));
  rig.now = at(10, 12);
  rig.app.tick(rig.now);
  CHECK(rig.sees("Done: 10 min."));
  CHECK(rig.tap(240, 670) && rig.app.screen() == Screen::Today);  // no question after a break
  CHECK(*rig.note().value("unwind") == 12 && rig.note().sessions.size() == 1);
  // Discard leaves nothing behind.
  rig.tap(350, 300);
  rig.now = at(10, 30);
  CHECK(rig.tap(124, 754) && rig.app.screen() == Screen::Today && !rig.note().running);
  CHECK(rig.note().value("deepwork") == nullptr);

  // A session survives leaving Pocket Habit, and midnight.
  rig.now = at(23, 50);
  rig.tap(350, 300);
  Rig later;
  later.card = rig.card;
  later.now = at(0, 20, 17);
  later.open();
  CHECK(later.sees("30 min") && later.note(17).running && !later.note(16).running);
  later.tap(430, 300);
  later.tap(240, 670);
  later.tap(124, 754);  // Skip the question
  CHECK(*later.note(17).value("deepwork") == 30 && later.note(17).sessions[0].satisfaction == 0);
}

// Time already spent on deep work is a session too, and asks how it went.
void test_session_after_the_fact() {
  Rig rig;
  rig.open();
  CHECK(rig.tap(100, 300) && rig.app.sheet_open() && rig.sees("Start a session"));
  rig.tap(180, 620);  // +15
  rig.tap(290, 620);  // +30
  CHECK(rig.sees("Save +45 min"));
  CHECK(rig.tap(300, 750) && rig.app.screen() == Screen::Rate);
  CHECK(*rig.note().value("deepwork") == 45 && rig.note().sessions.size() == 1);
  CHECK(rig.tap(240, 510) && rig.app.screen() == Screen::Today);  // So-so
  CHECK(rig.note().sessions[0].satisfaction == 2 && rig.note().sessions[0].start == 13 * 60 + 47);
  CHECK(rig.sees("Deep work +45 min"));
  // Back on the question keeps the session, without an answer.
  rig.tap(100, 300);
  rig.tap(72, 620);  // +5
  rig.tap(300, 750);
  CHECK(rig.app.back(rig.now) && rig.app.screen() == Screen::Today);
  CHECK(*rig.note().value("deepwork") == 50 && rig.note().sessions[1].satisfaction == 0);
}

// Answers begun before midnight belong to the day they are about.
void test_midnight() {
  Rig rig;
  rig.now = at(23, 58);
  rig.open();
  // No check-in today: the evening still offers its routine.
  CHECK(rig.sees("Good evening!") && !rig.sees("Morning routine"));
  CHECK(rig.tap(250, 180) && rig.app.screen() == Screen::Routine);
  CHECK(rig.sees("How satisfied are you with your day?"));
  rig.tap(240, 508);  // 8
  rig.now = at(0, 1, 17);
  CHECK(!rig.app.tick(rig.now) && rig.app.screen() == Screen::Routine);
  rig.tap(356, 754);  // Finish
  CHECK(rig.app.summary_shown());
  rig.tap(240, 750);  // Save
  CHECK(rig.note(16).day_rating == 8 && rig.note(16).evening_done && rig.day_note(17).empty());
  CHECK(rig.sees("Wed 16 Dec"));
  // The next touch turns the page before anything is logged on it.
  CHECK(rig.tap(kButtonRight, kTileRow1) && rig.sees("Thu 17 Dec"));
  CHECK(rig.app.value_today("exercise") == 0 && rig.day_note(17).empty());
  CHECK(rig.tap(kButtonRight, kTileRow1) && *rig.note(17).value("exercise") == 10);
}

// The quick check-in and the trends page.
void test_checkin_and_trends() {
  Rig rig;
  rig.now = at(7, 30);
  rig.open();
  CHECK(rig.tap(400, 180) && rig.app.screen() == Screen::CheckIn);  // Quick
  CHECK(rig.sees("3 more answers for a readiness score"));
  rig.tap(16 + 6 * 45 + 20, 86 + 40);       // sleep 7
  rig.tap(16 + 4 * 45 + 20, 86 + 94 + 40);  // energy 5
  CHECK(rig.sees("1 more answer for a readiness score"));
  rig.tap(16 + 8 * 45 + 20, 86 + 5 * 94 + 40);  // motivation 9
  CHECK(rig.sees("Readiness") && rig.sees("67"));
  rig.tap(16 + 4 * 45 + 20, 86 + 94 + 40);  // the same cell again clears the line
  CHECK(rig.sees("1 more answer for a readiness score"));
  rig.tap(16 + 4 * 45 + 20, 86 + 94 + 40);
  CHECK(rig.tap(300, 750) && rig.app.screen() == Screen::Today && rig.sees("Check-in saved"));
  CHECK(rig.checkins() == 1);
  const HabitHistory h = rig.history(1);
  CHECK(h.days[0].gauges[1] == 7.0 && h.days[0].gauges[0] == 5.0 && h.days[0].gauges[4] == 9.0 &&
        !h.days[0].gauges[2] && h.days[0].readiness == 67);
  // Tapping the card opens another check-in; Cancel writes nothing.
  CHECK(rig.tap(100, 120) && rig.app.screen() == Screen::CheckIn);
  CHECK(rig.tap(80, 750) && rig.app.screen() == Screen::Today && rig.checkins() == 1);

  rig.tap(kButtonRight, kTileRow1);
  CHECK(rig.tap(360, 770) && rig.app.screen() == Screen::Trends);
  CHECK(rig.sees("Check-ins: 1 of 30 days") && rig.sees("Exercise") && rig.sees("10 min"));
  CHECK(rig.tap(322, 28) && rig.sees("Check-ins: 1 of 7 days"));
  CHECK(rig.tap(434, 28) && rig.sees("Check-ins: 1 of 90 days") && rig.sees("10 min"));
  CHECK(rig.tap(120, 770) && rig.app.screen() == Screen::Today);
}

// Without a valid clock nothing can be dated; a card that refuses a write is said so.
void test_failures() {
  Rig rig;
  rig.app.open(std::nullopt);
  CHECK(rig.app.screen() == Screen::NoClock && rig.sees("The clock is not set"));
  CHECK(!rig.tap(240, 400) && rig.app.wants_close());
  rig.app.open(LocalStamp{1970, 1, 1, 0, 0});
  CHECK(rig.app.screen() == Screen::NoClock);

  rig.open();
  rig.card.fail_writes = true;
  rig.tap(kButtonRight, kTileRow1);
  CHECK(rig.app.value_today("exercise") == 0 && rig.sees("Could not save to the card"));
  CHECK(!rig.sees("Undo"));
  rig.tap(350, 300);  // a session cannot start either
  CHECK(rig.app.screen() == Screen::Today && !rig.app.today().running);
  rig.card.fail_writes = false;
  rig.tap(kButtonRight, kTileRow1);
  CHECK(rig.app.value_today("exercise") == 10 && rig.sees("Undo"));
  // An undo the card refuses removes nothing; a session it refuses to end keeps running.
  rig.card.fail_writes = true;
  rig.tap(400, 700);
  CHECK(rig.app.value_today("exercise") == 10 && rig.sees("Could not save to the card"));
  rig.card.fail_writes = false;
  rig.tap(350, 300);
  CHECK(rig.app.screen() == Screen::Focus);
  rig.now = at(15, 0);
  rig.card.fail_writes = true;
  rig.tap(240, 670);
  CHECK(rig.app.screen() == Screen::Today && rig.app.today().running &&
        rig.app.value_today("deepwork") == 0 && rig.sees("Could not save to the card"));
  rig.tap(430, 300);
  rig.tap(124, 754);  // Discard is refused as well
  CHECK(rig.app.today().running.has_value());
  rig.card.fail_writes = false;
  rig.tap(430, 300);
  rig.tap(240, 670);
  CHECK(rig.app.screen() == Screen::Rate && *rig.note().value("deepwork") == 28);
  rig.app.back(rig.now);

  // Leaving: the arrow of the Today page, or Back.
  CHECK(!rig.app.wants_close());
  rig.tap(30, 28);
  CHECK(rig.app.wants_close());
  rig.open();
  CHECK(!rig.app.back(rig.now) && rig.app.wants_close());
}

// A second tap that arrives before the page is drawn again lands on nothing.
void test_tap_before_redraw() {
  Rig rig;
  rig.open();
  CHECK(rig.tap(kBodyLeft, kTileRow1) && rig.app.sheet_open());
  CHECK(rig.tap(60, 750) && !rig.app.sheet_open());  // Close
  CHECK(!rig.app.tap(180, 620, rig.now));            // where "+15" was, with no draw in between
  CHECK(!rig.app.sheet_open() && rig.app.value_today("unwind") == 0);
  CHECK(rig.tap(kButtonRight, kTileRow1));
  CHECK(!rig.app.tap(kButtonRight, kTileRow1, rig.now) && rig.app.value_today("exercise") == 10);
  // Back does the same to the buttons of the page it leaves.
  rig.tap(360, 770);
  CHECK(rig.app.screen() == Screen::Trends && rig.app.back(rig.now));
  CHECK(!rig.app.tap(434, 28, rig.now) && rig.app.screen() == Screen::Today);
}

// An agent's entries and the device's add up; a new day starts empty.
void test_agents_and_days() {
  Rig rig;
  pb::memory::HabitLog log;
  log.when = at(10, 0);
  log.values = {{"exercise", 30}, {"junkfood", 1}};
  log.source = "Claude";
  CHECK(pb::memory::save_habit_log(
            [&rig](std::string_view p, std::string_view c) { return rig.card.create(p, c); }, log,
            pb::memory::default_habits())
            .ok);
  rig.open();
  CHECK(rig.app.value_today("exercise") == 30 && rig.app.value_today("junkfood") == 1);
  rig.tap(kButtonRight, kTileRow1);
  CHECK(rig.app.value_today("exercise") == 40 && *rig.note().value("exercise") == 10);
  rig.tap(400, 700);
  CHECK(rig.app.value_today("exercise") == 30);

  rig.tap(kButtonRight, kTileRow3);
  rig.now = at(0, 5, 17);
  CHECK(rig.app.tick(rig.now));  // midnight: a new page
  CHECK(rig.app.value_today("connection") == 0 && rig.app.value_today("exercise") == 0);
  CHECK(rig.tap(kButtonRight, kTileRow3) && *rig.note(17).value("connection") == 1 &&
        *rig.note(16).value("connection") == 1);
}

// A configuration written by RC4, or by an agent, and the second language.
void test_configuration() {
  Rig rig;
  rig.card.files["Areas/Habits/config/habits-2026-12-10-0800.md"] =
      "---\ntitle: Habits to track\ntype: habit-config\ndate: 2026-12-10\ntime: \"08:00\"\n"
      "habits: [exercise, alcohol, projects]\nlabels: [Exercise, Alcohol, Personal projects]\n"
      "units: [minutes, count, minutes]\ntags: [habits]\n---\n# Habits to track\n";
  rig.open();
  CHECK(rig.app.habits().size() == 3 && rig.sees("Personal projects") && rig.sees("Alcohol"));
  CHECK(!rig.sees("Deep work") && rig.sees("Bad habits"));
  // Two good habits are large tiles; an unknown minutes habit adds ten and can be timed.
  CHECK(rig.tap(420, 340) && rig.app.value_today("projects") == 10);
  CHECK(rig.tap(300, 340) && rig.app.sheet_open() && rig.sees("Start a session"));

  Rig fr;
  fr.app.set_language(pb::ui::Lang::Fr);
  fr.open();
  CHECK(fr.sees("Aujourd'hui") && fr.sees("Bonnes habitudes") && fr.sees("Décrocher") &&
        fr.sees("Herbe") && fr.sees("mer. 16 déc."));
  fr.tap(kButtonRight, kTileRow1);
  CHECK(fr.sees("Exercice +10 min") && fr.sees("Annuler"));
  // The owner's own label wins over the built-in translation.
  std::vector<pb::memory::HabitDef> mine = pb::memory::default_habits();
  mine[8].label = "Tisane";
  CHECK(pb::memory::save_habit_config(
            [&fr](std::string_view p, std::string_view c) { return fr.card.create(p, c); }, mine,
            at(9, 0))
            .ok);
  fr.open();
  CHECK(fr.sees("Tisane") && !fr.sees("Herbe") && fr.sees("Alcool"));
}

}  // namespace

int main() {
  (void)kDay;
  test_one_tap_and_undo();
  test_morning_routine();
  test_routine_skipped();
  test_evening_routine();
  test_sessions();
  test_session_after_the_fact();
  test_midnight();
  test_checkin_and_trends();
  test_failures();
  test_tap_before_redraw();
  test_agents_and_days();
  test_configuration();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
