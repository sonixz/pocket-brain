// Pocket Brain portal: removing a note without erasing it, and the versions the
// portal set aside (replaced or removed): list them, read one.
// SPDX-License-Identifier: MIT
//
// Restoring is not a route: the client reads a kept version and sends it back
// through notes/write, so a restore passes every check an edit passes and the
// version it replaces is kept in its turn.
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "pb/memory/engine.hpp"
#include "pb/note_path.hpp"
#include "pb/portal/service.hpp"
#include "service_internal.hpp"

namespace pb::portal {
namespace {

using detail::bad_request;
using detail::conflict;
using detail::error;
using detail::json_response;
using detail::kept_path;
using detail::parse_object;
using detail::split_kept;
using detail::storage_error;
using pb::mcp::HttpResponse;
using pb::memory::StoreStatus;

constexpr std::string_view kReplaced = "replaced";
constexpr std::string_view kDeleted = "deleted";

struct KeptVersion {
  std::string id;      // "<origin>/<kept path>", what history/read takes
  std::string path;    // the note it is a version of
  std::string prefix;  // the first 12 characters of its revision
  std::string_view origin;
  std::uint64_t size = 0;
};

}  // namespace

HttpResponse PortalService::delete_note(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["path"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with a \"path\" string");
  }
  const std::string_view path = in["path"].as<std::string_view>();
  const std::string_view base = in["base_revision"].is<std::string_view>()
                                    ? in["base_revision"].as<std::string_view>()
                                    : std::string_view();
  if (!is_revision(base)) {
    return bad_request("\"base_revision\" is the revision that was read");
  }
  const pb::PathCheck where = pb::validate_note_path(path);
  if (!where.ok()) {
    return error(400, "bad_path", pb::describe(where.error));
  }
  if (remover_ == nullptr || config_.trash_folder.empty()) {
    return error(501, "not_supported", "this reader cannot remove notes");
  }
  const std::string kept = kept_path(config_.trash_folder, path, base);
  std::string current;
  const StoreStatus found = store_.read(path, pb::memory::kMaxNoteReadBytes, current);
  if (found == StoreStatus::TooLarge) {
    return error(413, "too_large", "the note on the card is larger than 256 KB; it is left alone");
  }
  JsonDocument doc;
  doc["path"] = path;
  doc["deleted"] = true;
  doc["kept_as"] = std::string(kDeleted) + "/" + kept.substr(config_.trash_folder.size() + 1);
  if (found == StoreStatus::NotFound) {
    // Sent again after a lost answer: the note is gone and its copy is in the trash.
    std::string copy;
    if (store_.read(kept, pb::memory::kMaxNoteReadBytes, copy) == StoreStatus::Ok &&
        note_revision(copy) == base) {
      doc["already"] = true;
      return json_response(200, doc);
    }
    return error(404, "not_found", "no note at this path");
  }
  if (found != StoreStatus::Ok) {
    return storage_error();
  }
  const std::string current_revision = note_revision(current);
  if (current_revision != base) {
    return conflict("revision_mismatch", "the note changed since it was read; read it again", true,
                    current_revision);
  }
  // No removal without a copy of what is removed.
  const StoreStatus saved = store_.create(kept, current);
  if (saved != StoreStatus::Ok && saved != StoreStatus::Exists) {
    return error(500, "storage_error", "the note could not be kept; nothing was changed");
  }
  if (remover_->remove(path) != StoreStatus::Ok) {
    return storage_error();
  }
  if (indexer_ != nullptr) {
    indexer_->note_removed(path);
  }
  doc["already"] = false;
  return json_response(200, doc);
}

HttpResponse PortalService::list_history(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in)) {
    return bad_request("body must be a JSON object");
  }
  std::string_view only;
  if (!in["path"].isNull()) {
    if (!in["path"].is<std::string_view>()) {
      return bad_request("\"path\" is a note's path, or absent for every note");
    }
    only = in["path"].as<std::string_view>();
    const pb::PathCheck where = pb::validate_note_path(only);
    if (!where.ok()) {
      return error(400, "bad_path", pb::describe(where.error));
    }
  }

  std::vector<KeptVersion> versions;
  bool truncated = false;
  const auto collect = [&](const std::string& folder, std::string_view origin) {
    if (folder.empty()) {
      return;
    }
    std::vector<pb::memory::NoteInfo> files;
    // A folder that does not exist yet is an empty history, not an error.
    store_.list(folder, pb::kMaxDepth + 2, pb::memory::kMaxListedNotes, files);
    truncated = truncated || files.size() >= pb::memory::kMaxListedNotes;
    for (const pb::memory::NoteInfo& file : files) {
      if (file.path.size() <= folder.size() + 1 ||
          file.path.compare(0, folder.size(), folder) != 0) {
        continue;
      }
      const std::string_view kept = std::string_view(file.path).substr(folder.size() + 1);
      KeptVersion version;
      if (!pb::validate_note_path(kept).ok() || !split_kept(kept, version.path, version.prefix) ||
          !pb::validate_note_path(version.path).ok() || (!only.empty() && version.path != only)) {
        continue;
      }
      version.id = std::string(origin) + "/" + std::string(kept);
      version.origin = origin;
      version.size = file.size;
      versions.push_back(std::move(version));
    }
  };
  collect(config_.history_folder, kReplaced);
  collect(config_.trash_folder, kDeleted);
  std::sort(versions.begin(), versions.end(),
            [](const KeptVersion& a, const KeptVersion& b) { return a.id < b.id; });

  JsonDocument doc;
  doc["total"] = versions.size();
  if (versions.size() > kHistoryListMax) {
    versions.resize(kHistoryListMax);
    truncated = true;
  }
  doc["truncated"] = truncated;
  JsonArray out = doc["versions"].to<JsonArray>();
  for (const KeptVersion& version : versions) {
    JsonObject item = out.add<JsonObject>();
    item["id"] = version.id;
    item["origin"] = version.origin;
    item["path"] = version.path;
    item["revision_prefix"] = version.prefix;
    item["size"] = version.size;
  }
  return json_response(200, doc);
}

HttpResponse PortalService::read_history(std::string_view body) {
  JsonDocument in;
  if (!parse_object(body, in) || !in["id"].is<std::string_view>()) {
    return bad_request("body must be a JSON object with an \"id\" string");
  }
  const std::string_view id = in["id"].as<std::string_view>();
  const std::size_t slash = id.find('/');
  const std::string_view origin = id.substr(0, slash);
  const std::string_view kept =
      slash == std::string_view::npos ? std::string_view() : id.substr(slash + 1);
  std::string folder;
  if (origin == kReplaced) {
    folder = config_.history_folder;
  } else if (origin == kDeleted) {
    folder = config_.trash_folder;
  }
  std::string path;
  std::string prefix;
  // The id is checked like a note path: it cannot name anything outside the two folders.
  if (folder.empty() || !pb::validate_note_path(kept).ok() || !split_kept(kept, path, prefix) ||
      !pb::validate_note_path(path).ok()) {
    return error(400, "bad_id", "this is not the id of a kept version");
  }
  std::string text;
  switch (store_.read(folder + "/" + std::string(kept), pb::memory::kMaxNoteReadBytes, text)) {
    case StoreStatus::Ok:
      break;
    case StoreStatus::NotFound:
      return error(404, "not_found", "no kept version with this id");
    case StoreStatus::TooLarge:
      return error(413, "too_large", "the kept version is larger than 256 KB");
    default:
      return storage_error();
  }
  if (!valid_utf8(text)) {
    return error(422, "not_text", "the file is not UTF-8 text");
  }
  const std::string revision = note_revision(text);
  JsonDocument doc;
  doc["id"] = id;
  doc["origin"] = origin;
  doc["path"] = path;
  doc["size"] = text.size();
  doc["revision"] = revision;
  // False when the file no longer is the version its name says (changed by hand on the card).
  doc["intact"] = revision.compare(0, prefix.size(), prefix) == 0;
  doc["content"] = text;
  return json_response(200, doc);
}

}  // namespace pb::portal
