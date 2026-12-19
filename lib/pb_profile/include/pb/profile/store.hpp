// Which profile is in use on a card.
//
// Profiles are write-once files in one folder, named by the minute they were
// installed: Areas/Habits/profiles/profile-2027-06-14-0900.json. The newest
// file that the judge accepts is in use, and the date in its name is the
// profile's first day in use. A file the judge refuses changes nothing: the
// one before it stays in use, or none. Nothing here writes.
//
// A prototype (Loop 026, D-094 and D-097): no firmware picks a profile.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "pb/memory/note_store.hpp"
#include "pb/profile/engine.hpp"
#include "pb/profile/profile.hpp"

namespace pb::profile {

inline constexpr std::string_view kProfilesFolder = "Areas/Habits/profiles";
// Files looked at in that folder; a card with more is told so, not searched further.
inline constexpr std::size_t kMaxProfileFiles = 256;

// The moment a profile's file name carries.
struct ProfileStamp {
  Day day = 0;
  int minute_of_day = 0;  // 0..1439
  int serial = 1;         // 2 and up: another profile installed in the same minute
};

// "profile-2027-06-14-0900.json", or "profile-2027-06-14-0900-2.json" for a
// second one in the same minute. nullopt for any other name.
std::optional<ProfileStamp> parse_profile_name(std::string_view name);
std::string profile_file_name(const ProfileStamp& stamp);

struct InUse {
  std::string path;
  std::string sha256;  // of the file's bytes: the profile's identity
  std::size_t bytes = 0;
  Day in_use_since = 0;  // the day in the file's name
  Profile profile;
};

// A newer file that is not in use, and why: "not_yet" (dated after today),
// "unreadable" (the card would not give it), or the judge's code.
struct PassedOver {
  std::string path;
  std::string code;
};

struct Selection {
  std::optional<InUse> in_use;
  std::vector<PassedOver>
      passed_over;              // newest first; files older than the one in use are not opened
  std::size_t other_files = 0;  // files in the folder whose name is not a profile's
  bool folder_full = false;     // kMaxProfileFiles reached: older habits of naming may hide a file
};

// The profile in use on `today`. Reads the folder and, newest first, the
// files until one is accepted; writes nothing.
Selection select_profile(pb::memory::NoteStore& store, Day today);

}  // namespace pb::profile
