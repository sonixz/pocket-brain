# Contract · Pocket Hub panels ↔ the UX and branding stream

What the Hub stream (Loop 025) built in the page, and what the UX stream (« Pocket Hub UX & Branding », branch `am/pocket-brain-hub-habit-builder`, Loop 027) may rely on or restyle. Agreed in principle by message between the two sessions on 2026-12-18, to be confirmed by the owner.

## Panels added in Device

| Panel | Root id | Children the tests rely on | May the UX stream restyle? |
|---|---|---|---|
| « My device », write block | `#my-writes` inside `#mydev` | `#my-lock-state` (`data-open` when open), `#my-lock-form`, `#my-lock-typed`, `#my-lock-open`, `#my-lock-close`, `#my-release`, `#my-restore-from`, `#my-install`, `#my-restore`, `#my-write-hint` | yes; keep ids, keep the open lock in solid ink, keep « REAL WRITE » first in the warning |
| « MCP / My device » | `#mcp` (after `#mydev`) | `#mcp-tag` (`data-real` in real mode), `input[name=mcp-mode]`, `#mcp-config`, `#mcp-pair-text`, `#mcp-address`, `#mcp-port`, `#mcp-pin`, `#mcp-lookup`, `#mcp-save`, `#mcp-sim-code`, `#mcp-sim-approve`, `#mcp-sim-deny`, `#mcp-code`, `#mcp-pair-go`, `#mcp-pair-state`, `#mcp-paired`, `#mcp-test`, `#mcp-tools`, `#mcp-forget`, `#mcp-status`, `#mcp-tool-list`, `#mcp-query`, `#mcp-tool`, `#mcp-args`, `#mcp-query-go`, `#mcp-answer`, `#mcp-answer-tag`, `#mcp-answer-text`, `#mcp-journal` | yes; keep ids, and keep a visible Simulated/Real tag on the panel and on every answer |

- **Strings.** `my.writes.*`, `my.lock.*`, `my.release.*`, `my.restore.*`, `my.write.*`, `strip.write.*`, `mcp.*`, `refusal.<mcp codes>`, in English and Quebec French (`strings.mjs`).
- **Forms.** The page now has 11 forms (`test_web_page`). None has an `action` or a `method`.
- **The strip.** It says « Real write » during an install or restore job (`stripMode` returns `real_write`). It stays in ink, with no colour.

## Rules both streams keep

- **No secret in the page.** No input of type `password`, `hidden` or `file`, and no web storage (`test_no_control_reaches_usb_files_or_a_key`, `test_frontend_holds_no_key`).
  - The UX stream's planned exception is password inputs from a named list of ids, with `autocomplete=off`, no `name`, no `value`, in a form without `action`.
  - The Hub stream agrees to it if the owner confirms it. A test lists the ids.
- **Words a key-scanner flags stay out of the page's files.** That includes ids: `mcp-ask` was renamed `mcp-query` because it contains « sk- ».
- **Simulated and Real are never told apart by colour alone.** A tag carries the words.

## The secret store, shared

`hub/pocket_hub/secret_store.py`, `SecretStore(data_dir)`:

| Call | Who may call it | Note |
|---|---|---|
| `set(name, value)` | server side | `name` in `NAMES`; a value of 1 to 4096 characters |
| `has(name)`, `forget(name)` | server side, may be reflected to the page as true/false | |
| `get(name)` | the module that uses that secret, only | never in an answer |
| `protection` | may be shown | `dpapi-user` or `file-0600-not-encrypted` |

- **Two names, never mixed.**
  - `reader-mcp-token` belongs to `reader_mcp.py`.
  - `openai-api-key` is reserved for the AI Builder: nothing stores it yet.
- **The AI Builder never reads `reader-mcp-token`.** It never sends anything from the reader's link to an AI provider unless the owner chooses it item by item. A test should hold this when the builder lands.
- **A rehearsal key stays in memory.** The UX stream's in-memory key, prefixed `demo-`, does not go into the store.

## Shared files, and who touches what

The Hub stream changed these in Loop 025: `server.py`, `cli.py`, `index.html` (in `#mydev` and the new `#mcp` only), `app.js`, `core.mjs`, `strings.mjs`, `style.css`, `tests/test_web_page.py` (the form count), `tests/test_safety.py`, `tests/test_browser.py`.

The UX stream's Loop 027 (commit `bbe824f`, local, cut from `4717fea`) touches the same files:

- `server.py`: static entries, refusal codes, a `habit` argument, `/api/habit`, `habit_builder` in the status;
- `index.html`, `core.mjs`, `strings.mjs` and `app.js`: a seventh section, `#s-habit`;
- `test_web_page.py`: 10 forms there (the 7 both branches share, plus 3), 11 here (7 plus 4): 14 once both are in;
- `test_browser.py`: split into `BrowserCase` and `BrowserTests`. This is the largest conflict with this branch's new browser tests.

Its masked key field `hb-key` follows the password-input rule above. Whichever branch lands second rebases, and the owner decides the order. The Hub version (0.10.0 here) is raised by this branch only.
