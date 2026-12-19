// Which profile is in use on a card. See store.hpp.
// SPDX-License-Identifier: MIT
#include "pb/profile/store.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace pb::profile {

namespace {

constexpr std::string_view kPrefix = "profile-";
constexpr std::string_view kSuffix = ".json";

// The digits of `text` as a number, or -1 when it holds anything else.
int number(std::string_view text) noexcept {
  if (text.empty() || text.size() > 4) {
    return -1;
  }
  int value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return -1;
    }
    value = value * 10 + (c - '0');
  }
  return value;
}

struct Candidate {
  std::string path;
  ProfileStamp stamp;
};

bool newer(const Candidate& a, const Candidate& b) noexcept {
  if (a.stamp.day != b.stamp.day) {
    return a.stamp.day > b.stamp.day;
  }
  if (a.stamp.minute_of_day != b.stamp.minute_of_day) {
    return a.stamp.minute_of_day > b.stamp.minute_of_day;
  }
  return a.stamp.serial > b.stamp.serial;
}

}  // namespace

std::optional<ProfileStamp> parse_profile_name(std::string_view name) {
  // profile-YYYY-MM-DD-hhmm.json is 28 bytes; "-N" or "-NN" may follow the minute.
  if (name.size() < 28 || name.size() > 31 || name.substr(0, kPrefix.size()) != kPrefix ||
      name.substr(name.size() - kSuffix.size()) != kSuffix) {
    return std::nullopt;
  }
  const std::string_view body =
      name.substr(kPrefix.size(), name.size() - kPrefix.size() - kSuffix.size());
  const std::optional<Day> day = parse_day(body.substr(0, 10));
  if (!day || body.size() < 15 || body[10] != '-') {
    return std::nullopt;
  }
  const int hour = number(body.substr(11, 2));
  const int minute = number(body.substr(13, 2));
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
    return std::nullopt;
  }
  ProfileStamp stamp{*day, hour * 60 + minute, 1};
  if (body.size() > 15) {
    const int serial = body[15] == '-' ? number(body.substr(16)) : -1;
    if (serial < 2 || serial > 99 || body[16] == '0') {
      return std::nullopt;
    }
    stamp.serial = serial;
  }
  return stamp;
}

std::string profile_file_name(const ProfileStamp& stamp) {
  char time[16];
  std::snprintf(time, sizeof time, "-%02d%02d", (stamp.minute_of_day / 60) % 24,
                stamp.minute_of_day % 60);
  std::string name = std::string(kPrefix) + day_text(stamp.day) + time;
  if (stamp.serial > 1) {
    name += "-" + std::to_string(stamp.serial);
  }
  return name + std::string(kSuffix);
}

Selection select_profile(pb::memory::NoteStore& store, Day today) {
  Selection out;
  std::vector<pb::memory::NoteInfo> files;
  store.list(kProfilesFolder, 2, kMaxProfileFiles, files);
  out.folder_full = files.size() >= kMaxProfileFiles;
  const std::string folder = std::string(kProfilesFolder) + "/";
  std::vector<Candidate> candidates;
  for (pb::memory::NoteInfo& file : files) {
    // A name holds no '/': a file in a sub-folder never reads as a profile's name.
    const std::string_view path = file.path;
    const std::optional<ProfileStamp> stamp = path.substr(0, folder.size()) == folder
                                                  ? parse_profile_name(path.substr(folder.size()))
                                                  : std::nullopt;
    if (stamp) {
      candidates.push_back(Candidate{std::move(file.path), *stamp});
    } else {
      ++out.other_files;
    }
  }
  std::sort(candidates.begin(), candidates.end(), newer);
  for (Candidate& candidate : candidates) {
    if (candidate.stamp.day > today) {
      out.passed_over.push_back(PassedOver{std::move(candidate.path), "not_yet"});
      continue;
    }
    std::string bytes;
    const pb::memory::StoreStatus status = store.read(candidate.path, kMaxProfileBytes, bytes);
    if (status != pb::memory::StoreStatus::Ok) {
      const char* code = status == pb::memory::StoreStatus::TooLarge ? "too_large" : "unreadable";
      out.passed_over.push_back(PassedOver{std::move(candidate.path), code});
      continue;
    }
    Checked checked = check_profile(bytes);
    if (!checked.profile) {  // refused: the judge gives no profile, and at least one problem
      out.passed_over.push_back(
          PassedOver{std::move(candidate.path), checked.problems.front().code});
      continue;
    }
    InUse in_use;
    in_use.sha256 = digest_hex(bytes);
    in_use.bytes = bytes.size();
    in_use.in_use_since = candidate.stamp.day;
    in_use.path = std::move(candidate.path);
    in_use.profile = std::move(*checked.profile);
    out.in_use = std::move(in_use);
    break;
  }
  return out;
}

}  // namespace pb::profile
