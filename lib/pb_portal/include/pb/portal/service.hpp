// Pocket Brain portal: the routes of the web portal (API v1).
// SPDX-License-Identifier: MIT
//
// Like pb::mcp::HttpService, this layer takes a parsed HTTP request and returns
// a response; it owns no socket. The contract is docs/web-portal-api.md.
//   GET  /portal                       the page (one file)
//   GET  /portal/api/v1/session        who am I, is a login open
//   POST /portal/api/v1/session/login  the code shown on the device -> a session
//   POST /portal/api/v1/session/logout
//   POST /portal/api/v1/notes/list     notes of a PARA folder, by pages
//   POST /portal/api/v1/notes/read     one note and its revision
//   POST /portal/api/v1/notes/write    create, or replace the revision that was read
//   POST /portal/api/v1/import/check   would this note be accepted? (writes nothing)
//   POST /portal/api/v1/notes/delete   move the revision that was read to the trash
//   POST /portal/api/v1/habits/summary Pocket Habit's history by day (numbers only)
//   POST /portal/api/v1/habits/day     the notes that make up one day, the day note as fields
//   POST /portal/api/v1/habits/day/render  fields -> the day note's text (writes nothing)
//   POST /portal/api/v1/history/list   the versions the portal set aside
//   POST /portal/api/v1/history/read   one of them
// Note paths travel in the JSON body, never in the URL: the device logs the
// method, the path and the status of each request, and nothing else.
//
// The portal is a door of its own. It never looks at agent tokens, so an MCP
// token opens nothing here; and a portal session opens nothing on /mcp. It is
// the only network door that may replace a note (the MCP engine holds no
// NoteReplacer, D-032), and only for the revision the client read.
//
// The portal never erases. A replace first copies the replaced version to the
// history folder; a delete first copies the note to the trash folder. Both are
// outside the notebook, and the portal can list, read and so restore them.
#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "pb/mcp/http.hpp"
#include "pb/mcp/rate_limit.hpp"
#include "pb/memory/habits.hpp"
#include "pb/memory/note_store.hpp"
#include "pb/portal/auth.hpp"
#include "pb/portal/guard.hpp"
#include "pb/portal/note_check.hpp"

namespace pb::portal {

inline constexpr std::string_view kApiName = "pocket-brain-portal/1";
inline constexpr std::string_view kPagePath = "/portal";
inline constexpr std::string_view kApiPrefix = "/portal/api/v1/";
inline constexpr std::string_view kSessionCookie = "__Host-pb_session";
inline constexpr std::string_view kCsrfHeader = "x-pb-csrf";
// A note of kMaxPortalNoteBytes as a JSON string, with room for escapes.
inline constexpr std::size_t kMaxPortalBodyBytes = 2 * kMaxPortalNoteBytes + 1024;
inline constexpr std::size_t kListPageDefault = 500;
inline constexpr std::size_t kListPageMax = 1000;
// The most kept versions one history/list answers.
inline constexpr std::size_t kHistoryListMax = 1000;

// The page. The firmware gives one gzip file kept in flash; tests give text.
struct PortalPage {
  std::string body;
  bool gzip = false;
  std::string csp;  // see page_csp()
};

// Makes the page from one HTML file with at most one inline <script> and one
// inline <style>, written exactly so, without attributes. The policy names each
// by its SHA-256: any other script or style on the page does not run.
PortalPage page_from_html(std::string html);

// Told about each note the portal wrote or removed, so the search index follows.
class NoteIndexer {
 public:
  virtual ~NoteIndexer() = default;
  virtual void note_written(std::string_view path, std::string_view text) = 0;
  virtual void note_removed(std::string_view path) { (void)path; }
};

// Takes a note off the card. Kept apart from NoteStore, like NoteReplacer: the
// MCP engine holds a NoteStore, so no agent request can reach this. The portal
// calls it only after the note was copied to the trash folder.
class NoteRemover {
 public:
  virtual ~NoteRemover() = default;
  virtual pb::memory::StoreStatus remove(std::string_view path) = 0;
};

struct PortalConfig {
  GuardConfig guard;
  std::string device_name = "Pocket Brain";
  std::string firmware;  // version shown to a signed-in client, e.g. "0.7.0"
  // Where the note a write replaces is kept first ("" = nowhere). It is outside
  // the PARA folders, so no search and no agent ever reaches it.
  std::string history_folder = ".pocketbrain/history";
  // Where a deleted note is kept. Also outside the PARA folders.
  std::string trash_folder = ".pocketbrain/trash";
};

class PortalService {
 public:
  using LocalClock = std::function<std::optional<pb::memory::LocalStamp>()>;

  PortalService(PortalAuth& auth, pb::memory::NoteStore& store, pb::memory::NoteReplacer& replacer,
                PortalConfig config)
      : auth_(auth), store_(store), replacer_(replacer), config_(std::move(config)) {}

  // True when the path belongs to the portal: "/portal" or "/portal/...".
  static bool owns(std::string_view path) noexcept;

  pb::mcp::HttpResponse handle(const pb::mcp::HttpRequest& request);

  void set_page(PortalPage page) { page_ = std::move(page); }
  // Optional: backs off an address that keeps sending wrong login codes.
  void set_rate_limiter(pb::mcp::AuthRateLimiter* limiter) { limiter_ = limiter; }
  void set_indexer(NoteIndexer* indexer) { indexer_ = indexer; }
  // Optional: without it notes/delete answers 501 and the session does not list "delete".
  void set_remover(NoteRemover* remover) { remover_ = remover; }
  // Optional: the server's idle stop. A sign-in and every request of the session
  // count as activity; a look at the session status and a refused request do not.
  // The service can only feed it: how long the quiet time is, is not a request's to say.
  void set_idle_stop(ActivitySink* idle) { idle_ = idle; }
  // Optional: the device's local time, shown to a signed-in client so the page
  // can warn when the reader's clock or time zone is off.
  void set_local_clock(LocalClock clock) { local_clock_ = std::move(clock); }

 private:
  struct Caller {
    std::string token;
    bool via_cookie = false;
  };
  static Caller caller_of(const pb::mcp::HttpRequest& request);

  pb::mcp::HttpResponse page() const;
  pb::mcp::HttpResponse session_status(const pb::mcp::HttpRequest& request);
  pb::mcp::HttpResponse login(const pb::mcp::HttpRequest& request, std::string_view body);
  pb::mcp::HttpResponse logout(const Caller& caller);
  pb::mcp::HttpResponse list_notes(std::string_view body);
  pb::mcp::HttpResponse read_note(std::string_view body);
  pb::mcp::HttpResponse write_note(std::string_view body);
  pb::mcp::HttpResponse check_import(std::string_view body);
  pb::mcp::HttpResponse delete_note(std::string_view body);
  pb::mcp::HttpResponse habit_summary(std::string_view body);
  pb::mcp::HttpResponse habit_day(std::string_view body);
  pb::mcp::HttpResponse render_habit_day(std::string_view body);
  pb::mcp::HttpResponse list_history(std::string_view body);
  pb::mcp::HttpResponse read_history(std::string_view body);

  PortalAuth& auth_;
  pb::memory::NoteStore& store_;
  pb::memory::NoteReplacer& replacer_;
  PortalConfig config_;
  PortalPage page_;
  pb::mcp::AuthRateLimiter* limiter_ = nullptr;
  NoteIndexer* indexer_ = nullptr;
  NoteRemover* remover_ = nullptr;
  ActivitySink* idle_ = nullptr;
  LocalClock local_clock_;
};

}  // namespace pb::portal
