# Loop 026 — The Pocket Habit engine: a profile the reader can interpret, and the reader's MCP contract for Pocket Hub · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 · save as `loops/026-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-026` · Repository: existing — inspect before changing · Size: large

> **Note on loop0's warnings.** loop0 flagged that « any request sent to the owner's reader by this session » is out of scope while three promises mention the reader. There is no conflict. The promises are about what the contracts allow and about how claims are worded; they are kept on a computer, with the reader's own code run in the simulator. This session sends nothing to the reader: what only a reader can show is reported as not run.

## Objective
An architecture loop, on a computer only. (1) Say exactly what the reader's MCP server is: what was measured on the owner's reader with RC5, what RC6 adds and has never run, and what is only planned; then give Pocket Hub a contract it can build its « MCP / My device » section on: transport, address, pin, pairing, token, the tools that only read, limits, availability, errors, and a set of recorded exchanges that a probe replays against the real server code in the simulator. Read-only first; a write only after the owner's separate approval. (2) Design the configurable Pocket Habit engine: audit what RC6 really lets a person configure today, then define a versioned JSON profile (habits, goals and limits, modes, time budget, consistency) that a reader can validate and interpret offline, where it lives on the card, how revisions follow each other, how Hub and reader stay in agreement, how it would be exposed over authenticated MCP, and what RC5 and RC6 do with it. Deliver the schema, examples with the expected verdict for each, a validation test, and an isolated prototype of the validator and interpreter that is not part of the firmware. (3) Give the UX session the interface needs that follow from the reader's real limits. Nothing is flashed, no port is opened, nothing is merged or published, and the RC6 image stays the one already built.

## Context
- State at the start: branch am/pocket-brain-habit-engine-mcp-contract cut from 4717fea (Loop 024, draft pull request #22), itself stacked on Loop 022a (draft #20). RC5 (0.6.0) is on the owner's reader; RC6 (0.7.0, image c1943c59…d5b2, 5,846,832 bytes) is built and has never run on a reader.
- Four sessions work at once: Agent A (Loop 025, Pocket Hub: real restore and install behind guardrails, and « MCP / My device » over Wi-Fi), the UX session (Loop 027, « Build your own Pocket Habit » in the Hub, decisions D-080 to D-089), the first session on loop-012a (three presets, modes, budget and consistency as documents), and this one (Loop 026, decisions D-090 to D-099). The numbers were agreed with the UX session by message on 2026-12-18.
- Read in the code before writing this mission: the reader serves HTTPS only (ESP-IDF esp_https_server, one connection at a time) on port 8765 with a self-signed P-256 certificate; POST /mcp with a bearer token, POST /pair and GET /pair/<id>, GET /.well-known/pocket-brain, mDNS _pocketbrain._tcp; nine tools, six of them read-only; three permissions (read, write, habits). The owner wrote « HTTP »: there is no plain HTTP listener.
- Pocket Habit today (lib/pb_memory): the list of habits (1 to 12; key, label, unit, kind, step) is already configurable through a write-once note under Areas/Habits/config/ and the MCP tool pb_habit_setup. The six gauges, the routines, the sessions and the trends are fixed in the code. No goal, mode or budget exists in any firmware.
- Established while orienting: a JSON file under Areas/Habits/ cannot reach an RC6 reader over the network (MCP has no tool for it; the portal refuses it with bad_habit_path). Only the habit list can.
- No owner approval of D-051, D-052, D-053, D-055, D-056 has arrived; they stay proposed or assumed.

## Request (user’s words)
> « Nouveau mandat autorisé Pocket Brain: boucle d'architecture du moteur Pocket Habit configurable sur Crosspoint. Auditer capacités réelles de RC6, stockage SD, profils JSON versionnés, interprétation offline, synchronisation Hub-device, exposition MCP authentifiée, compatibilité et limites. Produire contrat/schema/test de validation et éventuellement prototype logiciel isolé; aucun flash, aucune écriture physique, aucune fusion ni publication. Coordonner interface avec agent A et UX; documenter via Loop0/Second Brain. »
> 
> « Ajout au mandat: auditer précisément serveur MCP sur X4 Pro RC6 (réel vs prévu), transport HTTP LAN Wi-Fi, endpoint, auth token, outils read-only, limitations mémoire/ESP32, disponibilité du service et schéma de découverte/connexion Pocket Hub. Fournir à agent A un contrat concret pour section Hub MCP et à UX besoins d'interface. Prévoir read-only initial, écritures seulement sur approbation. Aucun flash/écriture physique/fusion/publication. » (2026-12-18, evening)

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Local first, no cloud: a profile is interpreted on the reader with no network, and nothing in the contract needs a server outside the owner's home network.
- The owner approves on the reader: no contract here lets a computer gain a permission, write a note or install a profile without an action on the reader's screen.
- Nothing is shown as real that is not: every claim about the reader says whether it was measured on it, tested on a computer or only planned.
- Health data stays private: habit data needs the habits permission, no token, note or health value appears in a fixture, a log or a document.

## Decisions
### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **D-090 · Who talks to the reader:** Pocket Hub's own process is the MCP client, over HTTPS with the reader's key pinned; the Hub's page never calls the reader. — The reader refuses any browser Origin it does not know and a page cannot pin a certificate.
- **D-091 · Finding and recognising the reader:** The owner types the address the reader shows or pastes its pairing text; mDNS is a help, never a proof. The reader is recognised by the pin shown on its own screen. — The network proves nothing; the screen in the owner's hand does.
- **D-092 · Read-only first:** The Hub pairs with read, and with habits only when the owner asks; it calls only listed tools marked read-only. Any write needs a separate approval by the owner. — The direction is the owner's words of 2026-12-18; the details are proposed.
- **D-093 · The profile format:** One JSON file, pocket-habit-profile/1, strict (an unknown field is refused), small, identified by the SHA-256 of its bytes.
- **D-094 · Where profiles live:** Write-once files Areas/Habits/profiles/profile-rNNNNNN.json; the highest valid revision is in use; a bad one never stops the reader. — RC5 and RC6 never open that folder, and the habits permission already covers it.
- **D-095 · Who judges a profile:** The reader. The Hub checks with the same examples and expected verdicts so that both refuse the same files.
- **D-096 · Sync in stages:** Today: the habit list only, through pb_habit_setup. Later firmware: a read-only check tool first, then an install tool that names the revision it replaces. — Nothing of the later stages is built; each write needs the owner's approval.

### Assumed — revisit if the environment says otherwise
- **D-097 · The prototype stays outside the firmware:** lib/pb_profile is a host library; the RC6 image does not change in this loop. — The Hub stream has just integrated image c1943c59…; a third image under the same tag would undo that work.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- From Loop 022a: RC6 has never started on a reader; the wiring of the idle-stop setting (NVS, menu, screen) was compiled and read, never run.
- From Loop 022a: no real MCP client was connected to an RC6 server; how each client shows the `instructions` sentence is unknown.
- From Loop 022a: the owner's answers on D-051, D-052, D-053, D-055, D-056 and on the details of D-054.
- From the RC5 check of 2026-12-17: pb_list_notes with the folder Areas/Habits answers « No notes »; a refusal for lack of the habits permission names the write permission; a token with habits and without write is offered pb_habit_log and pb_habit_setup in the tool list.

## Scope
- Audit document docs/reader-mcp.md: for the reader's MCP server, each fact with its status (measured on the reader with RC5, established on a computer, never run on a reader, planned) and its source: transport and TLS, address and discovery, pairing, token and permissions, the nine tools with their read-only flag, limits in bytes and in connections, when the service is up, what a stopped server looks like, errors.
- Contract for Pocket Hub's MCP section, contracts/reader-mcp/1/: a machine-readable description (endpoint, headers, methods, tools and their input schemas, the allow-list of read-only tools, limits, error codes, connection states) and exchanges recorded from the real server code.
- A probe in Python's standard library that replays the contract against a server over HTTPS with the pin checked, in read-only mode by default, never printing a token; run against the simulator in the test suite. It can be pointed at another server, such as a mock, to say whether that server behaves like the reader.
- Architecture document docs/pocket-habit-engine.md: what is fixed and what is configurable in RC6, the profile format, storage on the card, revisions, offline interpretation, fallback, Hub to reader sync in stages, MCP exposure, compatibility with RC5 and RC6, limits; explained Mermaid diagrams.
- Profile contract contracts/pocket-habit-profile/1/: JSON Schema, valid and invalid examples, expected.json with the verdict and the error code for each.
- Isolated prototype lib/pb_profile (C++17, host only, not linked into the firmware): bounded parse, validation with stable codes, the plan of a day (mode, goals, budget), consistency over a window, and the habit list an RC5 or RC6 reader can take today; a small command-line tool that runs it on a file.
- Tests in make test: every example reaches its verdict with the C++ validator; the schema reaches the structural verdicts through a small standard-library checker that refuses any keyword it does not know; deliberate faults.
- Interface needs for the UX session and for Agent A, docs/hub-reader-interface-needs.md: states and wording the screens must be able to show, limits to enforce, what must never be shown as real.
- DECISIONS.md D-090 to D-099 with their true status, STATUS.md, loops/TRACKER.md, BACKLOG.md, devlog page, report; Second Brain proposals; draft pull request.

## Out of scope
- Any flash, backup, erase, reset, eFuse, unlock, bootloader, serial port, or any request sent to the owner's reader by this session.
- Any change to firmware/, to the libraries the firmware links, or to the RC6 image; any new MCP tool on the reader. They are designed here and built only after the owner's approval.
- Any file under hub/, any other session's worktree or branch; starting or steering a session.
- Merge, GitHub Release, tag, publication, repository settings.
- The Hub's MCP client and its page (Agent A, Loop 025), the builder's interface and its AI conversation (UX session, Loop 027), the content of the three presets (session on loop-012a).
- Storing or handling an API key for an AI provider.
- Recording any decision as confirmed without the owner's explicit answer.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the server, the tools, the firmware service and the Pocket Habit model; read what the reader measured under RC5 from the dated records; read the other sessions' branches and screens, never write to them.
- **Plan:** Deliver the MCP contract first: Agent A is building its client now.
- **Build:** Record the exchanges from the simulator with a throwaway identity; build the profile prototype outside every library the firmware links.
- **Validate:** Deliberate faults for the probe and for the validator; build the firmware once and compare the image digest with Loop 022a.
- **Document:** Each claim marked measured, established, never run or planned; no health value, no token, no hardware identifier.

## Acceptance criteria
- [ ] Experience: A person opening docs/reader-mcp.md reads in the first screen whether the MCP server exists on the reader today, on which firmware, and what has never run.
- [ ] Experience: Someone building the Hub can check their client or their mock against the reader's behaviour with one documented command, with no reader and no account.
- [ ] Experience: Someone building the builder can validate a profile file with one documented command and reads, for a refused file, which field and why, in one sentence.
- [ ] Experience: Nobody has to read C++ to know the limits: they are in one table per contract.
- [ ] Experience: The owner never has to paste a token anywhere: the contract has it stored by the Hub once, at pairing, and never shown again.
- [ ] docs/reader-mcp.md gives, for transport, address, discovery, pairing, token, permissions, each of the nine tools, each limit and the availability of the service, one status among the four and a source (file and line, test, or dated measurement).
- [ ] contracts/reader-mcp/1/ exists; the probe replays it against the simulator over HTTPS with the pin checked and reports every exchange as matching; the run is part of the test suite.
- [ ] The probe, left to itself, calls no tool whose readOnlyHint is false, and its output and the simulator's log contain no token (checked by a test).
- [ ] At least three deliberate changes to the server's behaviour or to the contract make the probe fail.
- [ ] contracts/pocket-habit-profile/1/ holds the schema, at least 6 valid and 20 invalid examples and expected.json; the C++ validator reaches every verdict and code; the schema checker reaches every structural verdict; both in make test.
- [ ] The prototype computes the plan of a day and the consistency of a window for the examples, with host tests under ASan and UBSan, 0 failures; at least 8 deliberate faults in the validator or the interpreter are caught.
- [ ] For every valid example, the derived habit list is accepted by the firmware's own check_habits and by the real pb_habit_setup tool run in memory.
- [ ] The firmware build from this branch gives the same firmware.bin as Loop 022a: SHA-256 c1943c598e3c8dce59559b7487b4b2b52f81660c71ae8cd9ee82f4ed75b9d5b2.
- [ ] git diff against the base shows no change under hub/, firmware/, or the libraries the firmware links.
- [ ] make format-check, lint, tidy, scan, test, e2e and site pass; Mermaid diagrams pass the lint; CI is green on the draft pull request.
- [ ] The report is validated by loop0 and says what was not run; the Second Brain holds the owner's directive, the decisions as proposed, the coordination notes and the journal as proposals.
- [ ] Agent A and the UX session can read the contracts on the pushed branch; the presets of the session on loop-012a are checked against the validator, or the report says they were not available.
- [ ] Real use: the package imported and used from a small consumer program (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/026-mission.md` and the report as `loops/026-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-026.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Four sessions edit shared files (TRACKER, DECISIONS, STATUS, devlog index): conflicts when the branches are stacked. Keep the edits append-only and short.
- The presets session may publish example JSON that differs from this schema: reconcile names where it costs nothing, list the rest.
- A contract written from the code can drift from the code: every exchange is recorded from the real server and replayed in the test suite.
- RC6 has never run on a reader: nothing here may read as if it had.
- A fixture could carry a token or a health value: fixtures are made with a throwaway identity and made-up data, and the public scan runs before each commit.
- Goals and consistency touch how a person feels about their days: the wording rules are a proposal for the owner, not a decision.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/026-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-026"
}
```
