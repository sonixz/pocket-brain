#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes the example files of the exchange format: test/fixtures/exchange/.

    python3 -I tools/pbexchange/make_fixtures.py [folder]

Each file is an archive a reader of the format must judge the same way; the verdicts
are in expected.json, written here by hand next to each case (they are the contract,
not the output of a program). The files are deterministic: running this again gives
the same bytes, which the test checks. Every note in them is invented.
"""

from __future__ import annotations

import json
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pbexchange as px  # noqa: E402

STAMP = "2026-12-17T09:05:00-05:00"

DAY = (
    '---\ntitle: Day 2026-12-16\ntype: habit-day\ndate: 2026-12-16\ntime: "21:04"\n'
    "sleep_hours: 7\nday: 6\nexercise: 30\nsource: device\ntags: [habits, day]\n---\n# Day 2026-12-16\n"
)
NOTES = {
    "Projects/plan.md": "---\ntitle: Plan\ntags: [portal]\n---\n# Plan\nShip the portal.\n",
    "Inbox/idea.md": "An idea, not sorted yet.\n",
    "Resources/café.md": "# Café\nUn allongé, s'il vous plaît.\n",
    "Resources/list.json": '{"books": ["one", "two"]}\n',
    "Areas/Habits/2026-12/2026-12-16-day.md": DAY,
}
GOOD = {path: text.encode("utf-8") for path, text in NOTES.items()}


def entry(name, content, **changes):
    """One file of a crafted ZIP. `changes` lie about it: flags, method, crc, size, packed."""
    raw = name if isinstance(name, bytes) else name.encode("utf-8")
    method = changes.get("method", 0)
    if method == 8 and "packed" not in changes:
        packer = zlib.compressobj(9, zlib.DEFLATED, -15)
        packed = packer.compress(content) + packer.flush()
    else:
        packed = changes.get("packed", content)
    return {
        "name": raw,
        "flags": changes.get("flags", 0x0800 if any(b > 0x7F for b in raw) else 0),
        "method": method,
        "crc": changes.get("crc", zlib.crc32(content) & 0xFFFFFFFF),
        "size": changes.get("size", len(content)),
        "packed": packed,
    }


def craft(entries, *, total=None):
    """A ZIP that says exactly what `entries` say, true or not."""
    dos_time, dos_date = px._dos_stamp(STAMP)
    body = bytearray()
    central = bytearray()
    for e in entries:
        head = struct.pack(
            "<HHHHHIIIHH", 20, e["flags"], e["method"], dos_time, dos_date, e["crc"], len(e["packed"]), e["size"], len(e["name"]), 0
        )
        offset = len(body)
        body += px.LOCAL + head + e["name"] + e["packed"]
        central += px.CENTRAL + struct.pack("<H", 20) + head + struct.pack("<HHHII", 0, 0, 0, 0, offset) + e["name"]
    count = len(entries) if total is None else total
    return bytes(body) + bytes(central) + px.EOCD + struct.pack("<HHHHIIH", 0, 0, count, count, len(central), len(body), 0)


def manifest_bytes(notes, **extra):
    """A manifest for `notes`: a dict path -> bytes, or a list of ready entries."""
    listed = (
        notes
        if isinstance(notes, list)
        else [{"path": p, "size": len(notes[p]), "sha256": px.sha256_hex(notes[p])} for p in sorted(notes)]
    )
    manifest = {"format": px.FORMAT, "exported_at": STAMP, "generator": "make_fixtures", "complete": True, "notes": listed, "skipped": []}
    manifest.update(extra)
    return (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def with_manifest(notes, files, **extra):
    return craft([entry(px.MANIFEST_NAME, manifest_bytes(notes, **extra))] + files)


def ok(path, content):
    return {"path": path, "verdict": "ok", "size": len(content), "sha256": px.sha256_hex(content)}


def good_report(container, notes=None):
    notes = GOOD if notes is None else notes
    return {"archive": "ok", "container": container, "manifest": True, "complete": True, "notes": [ok(p, notes[p]) for p in sorted(notes)], "ignored": []}


def cases():
    out = {}
    plan, idea = GOOD["Projects/plan.md"], GOOD["Inbox/idea.md"]

    # 1 to 3: the same five notes in the three shapes a writer may choose.
    out["good-stored.zip"] = (px.write_archive(GOOD, exported_at=STAMP, generator="make_fixtures"), good_report("zip"))
    out["good-deflated.zip"] = (px.write_archive(GOOD, exported_at=STAMP, generator="make_fixtures", deflate=True), good_report("zip"))
    out["good-bundle.json"] = (px.write_bundle(GOOD, exported_at=STAMP, generator="make_fixtures"), good_report("json"))

    # 4: a plain ZIP of a card folder, with no manifest: nothing vouches for the notes.
    out["plain.zip"] = (
        craft([entry("Projects/plan.md", plan), entry("readme.txt", b"not a note\n"), entry("Inbox/idea.md", idea), entry("Elsewhere/x.md", b"x\n"), entry("Inbox/", b"")]),
        {
            "archive": "ok", "container": "zip", "manifest": False, "complete": False,
            "notes": [ok("Projects/plan.md", plan), ok("Inbox/idea.md", idea), {"path": "Elsewhere/x.md", "verdict": "bad_path"}],
            "ignored": ["readme.txt"],
        },
    )

    # 5: the bytes of a note are not the ones the manifest vouches for (same length).
    changed = plan.replace(b"Ship", b"Shop")
    out["bad-hash.zip"] = (
        with_manifest({"Projects/plan.md": plan, "Inbox/idea.md": idea}, [entry("Inbox/idea.md", idea), entry("Projects/plan.md", changed)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [ok("Inbox/idea.md", idea), {"path": "Projects/plan.md", "verdict": "hash_mismatch"}], "ignored": []},
    )

    # 6: the manifest's size is wrong.
    out["bad-size.zip"] = (
        with_manifest([{"path": "Inbox/idea.md", "size": len(idea) + 1, "sha256": px.sha256_hex(idea)}], [entry("Inbox/idea.md", idea)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True, "notes": [{"path": "Inbox/idea.md", "verdict": "size_mismatch"}], "ignored": []},
    )

    # 7: paths that would leave the notebook or that the card cannot hold.
    bad_paths = ["../escape.md", "Projects/../x.md", "/abs.md", "Inbox/.hidden.md", "Outside/x.md", "Inbox/bad:name.md", "Inbox/x.txt", "Projects\\win.md", "Inbox/trailing /x.md", "plan.md"]
    listed = [{"path": p, "size": 2, "sha256": px.sha256_hex(b"x\n")} for p in bad_paths] + [{"path": "Inbox/idea.md", "size": len(idea), "sha256": px.sha256_hex(idea)}]
    out["bad-paths.zip"] = (
        with_manifest(listed, [entry(p, b"x\n") for p in bad_paths] + [entry("Inbox/idea.md", idea)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [{"path": p, "verdict": "bad_path"} for p in bad_paths] + [ok("Inbox/idea.md", idea)],
         "ignored": []},  # listed by the manifest, so judged and refused, not ignored
    )

    # 8: the same path twice, and a path that differs only by case (one file on a FAT card).
    twice = {"path": "Inbox/idea.md", "size": len(idea), "sha256": px.sha256_hex(idea)}
    out["duplicate.zip"] = (
        with_manifest([twice, twice, {"path": "Inbox/IDEA.md", "size": len(idea), "sha256": px.sha256_hex(idea)}], [entry("Inbox/idea.md", idea), entry("Inbox/IDEA.md", idea)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [ok("Inbox/idea.md", idea), {"path": "Inbox/idea.md", "verdict": "duplicate_path"}, {"path": "Inbox/IDEA.md", "verdict": "duplicate_path"}],
         "ignored": []},
    )

    # 9: listed, and not in the archive.
    out["missing.zip"] = (
        with_manifest({"Projects/plan.md": plan, "Inbox/idea.md": idea}, [entry("Inbox/idea.md", idea)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [ok("Inbox/idea.md", idea), {"path": "Projects/plan.md", "verdict": "missing"}], "ignored": []},
    )

    # 10: an encrypted entry, and a compression method the format does not use.
    out["unsupported.zip"] = (
        with_manifest({"Projects/plan.md": plan, "Inbox/idea.md": idea}, [entry("Inbox/idea.md", idea, flags=0x0001), entry("Projects/plan.md", plan, method=12, packed=plan)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [{"path": "Inbox/idea.md", "verdict": "unsupported"}, {"path": "Projects/plan.md", "verdict": "unsupported"}], "ignored": []},
    )

    # 11: the ZIP itself lies: a size that is not the data's, a wrong CRC, a cut stream.
    long_text = b"The same line, again and again.\n" * 40
    packer = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = packer.compress(long_text) + packer.flush()
    lying = {"Inbox/idea.md": idea, "Projects/plan.md": plan, "Resources/long.md": long_text, "Resources/cut.md": long_text}
    out["damaged.zip"] = (
        with_manifest(
            lying,
            [
                entry("Inbox/idea.md", idea, crc=0x12345678),
                entry("Projects/plan.md", plan, size=len(plan) + 3),
                entry("Resources/long.md", long_text, method=8, size=len(long_text) - 1),
                entry("Resources/cut.md", long_text, method=8, packed=packed[: len(packed) // 2]),
            ],
        ),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [{"path": p, "verdict": "damaged"} for p in sorted(lying)], "ignored": []},
    )

    # 12: a file the manifest does not list is not imported.
    out["unlisted.zip"] = (
        with_manifest({"Inbox/idea.md": idea}, [entry("Inbox/idea.md", idea), entry("Projects/plan.md", plan), entry("notes.txt", b"hello\n")]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True, "notes": [ok("Inbox/idea.md", idea)], "ignored": ["Projects/plan.md", "notes.txt"]},
    )

    # 13: bytes that are not UTF-8 text, with a manifest that is right about them.
    latin = "# Café\n".encode("latin-1")
    out["not-text.zip"] = (
        with_manifest({"Resources/latin.md": latin, "Inbox/idea.md": idea}, [entry("Inbox/idea.md", idea), entry("Resources/latin.md", latin)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [ok("Inbox/idea.md", idea), {"path": "Resources/latin.md", "verdict": "not_text"}], "ignored": []},
    )

    # 14: larger than any note the reader reads; a small file that would unpack to megabytes.
    big = b"a" * (px.MAX_NOTE_BYTES + 1)
    bomb = b"\n" * (8 * 1024 * 1024)
    bomb_packer = zlib.compressobj(9, zlib.DEFLATED, -15)
    bomb_packed = bomb_packer.compress(bomb) + bomb_packer.flush()
    listed = [
        {"path": "Resources/big.md", "size": len(big), "sha256": px.sha256_hex(big)},
        {"path": "Resources/bomb.md", "size": 10, "sha256": px.sha256_hex(b"0123456789")},
        {"path": "Inbox/idea.md", "size": len(idea), "sha256": px.sha256_hex(idea)},
    ]
    out["too-large.zip"] = (
        with_manifest(listed, [entry("Resources/big.md", big, method=8), entry("Resources/bomb.md", b"0123456789", method=8, packed=bomb_packed), entry("Inbox/idea.md", idea)]),
        {"archive": "ok", "container": "zip", "manifest": True, "complete": True,
         "notes": [{"path": "Resources/big.md", "verdict": "too_large"}, {"path": "Resources/bomb.md", "verdict": "too_large"}, ok("Inbox/idea.md", idea)], "ignored": []},
    )

    # 15 to 18: files that are not an archive of this format at all.
    out["bad-manifest.zip"] = (
        craft([entry(px.MANIFEST_NAME, manifest_bytes({"Inbox/idea.md": idea}, format="pocket-brain-export/2")), entry("Inbox/idea.md", idea)]),
        {"archive": "bad_manifest", "container": "zip"},
    )
    out["bad-manifest-notes.zip"] = (
        craft([entry(px.MANIFEST_NAME, manifest_bytes([{"path": "Inbox/idea.md", "size": "24"}])), entry("Inbox/idea.md", idea)]),
        {"archive": "bad_manifest", "container": "zip"},
    )
    out["not-an-archive.zip"] = (b"PK is how a ZIP starts, and this is not one.\n", {"archive": "not_an_archive", "container": "zip"})
    whole = px.write_archive({"Inbox/idea.md": idea}, exported_at=STAMP, generator="make_fixtures")
    out["cut.zip"] = (whole[: len(whole) - 30], {"archive": "not_an_archive", "container": "zip"})
    out["zip64.zip"] = (craft([entry("Inbox/idea.md", idea)], total=0xFFFF), {"archive": "unsupported_archive", "container": "zip"})
    out["plain-text.md"] = (b"# A note\nNot an archive: import it as a loose file.\n", {"archive": "not_an_archive", "container": ""})

    # 19: a bundle with the same faults a ZIP can have.
    bundle = {
        "format": px.FORMAT, "exported_at": STAMP, "generator": "make_fixtures", "complete": False,
        "notes": [
            {"path": "Inbox/idea.md", "size": len(idea), "sha256": px.sha256_hex(idea), "content": idea.decode()},
            {"path": "Projects/plan.md", "size": len(plan), "sha256": px.sha256_hex(plan), "content": changed.decode()},
            {"path": "../escape.md", "size": 2, "sha256": px.sha256_hex(b"x\n"), "content": "x\n"},
            {"path": "Inbox/idea.md", "size": len(idea), "sha256": px.sha256_hex(idea), "content": idea.decode()},
            {"path": "Resources/short.md", "size": 99, "sha256": px.sha256_hex(b"short\n"), "content": "short\n"},
            {"path": "Resources/nothing.md", "size": 2, "sha256": px.sha256_hex(b"x\n")},
        ],
        "skipped": [{"path": "Resources/huge.md", "reason": "too_large"}],
    }
    out["bad-bundle.json"] = (
        (json.dumps(bundle, indent=2, ensure_ascii=False) + "\n").encode("utf-8"),
        {"archive": "ok", "container": "json", "manifest": True, "complete": False,
         "notes": [
             ok("Inbox/idea.md", idea),
             {"path": "Projects/plan.md", "verdict": "hash_mismatch"},
             {"path": "../escape.md", "verdict": "bad_path"},
             {"path": "Inbox/idea.md", "verdict": "duplicate_path"},
             {"path": "Resources/short.md", "verdict": "size_mismatch"},
             {"path": "Resources/nothing.md", "verdict": "missing"},
         ],
         "ignored": []},
    )
    out["bad-bundle-format.json"] = (b'{"format": "something-else/1", "notes": []}\n', {"archive": "bad_manifest", "container": "json"})
    return out


# Note paths and whether the reader accepts them: the same table is read by the C++ test
# (pb::validate_note_path), by this tool's test and by the page's test.
PATHS = [
    ("Inbox/idea.md", True), ("Projects/a/b/c/d/e.md", True), ("Areas/Habits/2026-12/2026-12-16-day.md", True),
    ("Resources/list.json", True), ("Archives/2025/old note.md", True), ("Resources/café.md", True),
    ("Inbox/a.b.c.md", True), ("Inbox/" + "n" * 61 + ".md", True),
    ("", False), ("Inbox", False), ("Inbox/", False), ("idea.md", False), ("/Inbox/idea.md", False),
    ("Inbox//idea.md", False), ("Inbox/./idea.md", False), ("Inbox/../idea.md", False), ("../Inbox/idea.md", False),
    ("Inbox\\idea.md", False), ("inbox/idea.md", False), ("Notes/idea.md", False), ("Inbox/.idea.md", False),
    (".pocketbrain/history/Projects/plan.md", False), ("Inbox/idea.txt", False), ("Inbox/idea.MD", False),
    ("Inbox/idea", False), ("Inbox/bad:name.md", False), ("Inbox/what?.md", False), ("Inbox/a*b.md", False),
    ("Inbox/a|b.md", False), ("Inbox/<a>.md", False), ('Inbox/"a".md', False), ("Inbox/tab\there.md", False),
    ("Inbox/folder /idea.md", False), ("Inbox/folder./idea.md", False), ("Inbox/" + "n" * 62 + ".md", False),
    ("Projects/a/b/c/d/e/f.md", False), ("Projects/" + "/".join(["d" * 60] * 4) + ".md", False),
]


def main(argv):
    folder = Path(argv[0]) if argv else Path(__file__).resolve().parents[2] / "test" / "fixtures" / "exchange"
    folder.mkdir(parents=True, exist_ok=True)
    expected = {}
    for name, (data, report) in sorted(cases().items()):
        (folder / name).write_bytes(data)
        expected[name] = report
    (folder / "expected.json").write_text(json.dumps({"format": px.FORMAT, "files": expected}, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    (folder / "paths.json").write_text(
        json.dumps({"about": "Note paths and whether the reader accepts them (pb::validate_note_path).", "paths": [{"path": p, "ok": good} for p, good in PATHS]}, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
        newline="\n",
    )
    print(f"{len(expected)} example files, {len(PATHS)} paths -> {folder}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
