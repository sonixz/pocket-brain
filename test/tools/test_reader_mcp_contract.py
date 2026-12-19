#!/usr/bin/env python3
"""Checks the reader MCP contract's files and the probe that replays them, without a server.

The probe against the simulator is `make e2e` (test/e2e/reader_mcp_contract.sh).
Run: python3 -I test/tools/test_reader_mcp_contract.py
"""
import base64
import contextlib
import glob
import importlib.util
import io
import json
import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONTRACT = os.path.join(ROOT, "contracts", "reader-mcp", "1")
SPEC = importlib.util.spec_from_file_location(
    "reader_mcp_contract", os.path.join(ROOT, "test", "e2e", "reader_mcp_contract.py"))
probe = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(probe)

# A throwaway self-signed P-256 certificate (CN probe-test.invalid) made with openssl for this
# test; its key was never kept. The pin is what openssl computes for it:
#   openssl x509 -pubkey -noout | openssl pkey -pubin -outform der | openssl dgst -sha256 -binary | base64
TEST_CERTIFICATE = (
    "MIIBjjCCATWgAwIBAgIUBOp5YkVbW/wJFobjDj5Qe611pk0wCgYIKoZIzj0EAwIwHTEbMBkGA1UEAwwScHJvYmUt"
    "dGVzdC5pbnZhbGlkMB4XDTI2MTIxOTAwMDk0MloXDTM2MTIxNjAwMDk0MlowHTEbMBkGA1UEAwwScHJvYmUtdGVz"
    "dC5pbnZhbGlkMFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEVLXFg/sucmIp/3vDM9sZy4ljQCQvRqfvd1ghT8Wg"
    "ZmABWw2DvoUdArnKNhD8NNDfg4CtMADe/z3p+TEepqxLyaNTMFEwHQYDVR0OBBYEFOFen6mHmcIPT4pGa2904V5/"
    "fKzLMB8GA1UdIwQYMBaAFOFen6mHmcIPT4pGa2904V5/fKzLMA8GA1UdEwEB/wQFMAMBAf8wCgYIKoZIzj0EAwID"
    "RwAwRAIgC4l5nUh4rdJvHxod5grQWX+oNf8UmN0Cr+a/6hEDADQCIA0ITnVLhS72bpN7L1zLd9n8S43vFDUDlp2rFjK3OXpj")
TEST_PIN = "1z+J1TBlcTb3d/k1Kxxfw49EXg80wUeDhlz8oGIfF1g="


def load(name):
    with open(os.path.join(CONTRACT, name), encoding="utf-8") as source:
        return json.load(source)


def fixtures():
    return [(os.path.basename(path), load(os.path.join("fixtures", os.path.basename(path))))
            for path in sorted(glob.glob(os.path.join(CONTRACT, "fixtures", "*.json")))]


class Pin(unittest.TestCase):
    def test_pin_is_the_one_openssl_computes(self):
        self.assertEqual(probe.spki_pin(base64.b64decode(TEST_CERTIFICATE)), TEST_PIN)

    def test_a_cut_certificate_is_an_error_not_a_pin(self):
        der = base64.b64decode(TEST_CERTIFICATE)
        for cut in (0, 1, 3, 40, len(der) - 1):
            with self.assertRaises(probe.ProbeError):
                probe.spki_pin(der[:cut])
        with self.assertRaises(probe.ProbeError):
            probe.spki_pin(b"\x04" + der[1:])  # not a SEQUENCE

    def test_the_three_ways_a_pin_is_written(self):
        url_safe = TEST_PIN.replace("+", "-").replace("/", "_").rstrip("=")
        for text in (TEST_PIN, "sha256//" + TEST_PIN, url_safe, "  sha256//" + TEST_PIN + "\n"):
            self.assertEqual(probe.normal_pin(text), TEST_PIN)
        for text in ("", "sha256//", "AAAA", "not base64 at all!", TEST_PIN[:-4]):
            with self.assertRaises(probe.ProbeError):
                probe.normal_pin(text)


class Matching(unittest.TestCase):
    def problems(self, expected, actual, known=None):
        found = []
        probe.match(expected, actual, known or probe.Known(), "body", found)
        return found

    def test_an_object_may_hold_more_than_the_contract_names(self):
        self.assertEqual(self.problems({"a": 1}, {"a": 1, "b": 2}), [])
        self.assertEqual(len(self.problems({"a": 1}, {"b": 2})), 1)
        self.assertEqual(len(self.problems({"a": 1}, [1])), 1)

    def test_absent_fields(self):
        self.assertEqual(self.problems({"$absent": ["token"]}, {"status": "pending"}), [])
        self.assertEqual(len(self.problems({"$absent": ["token"]}, {"token": "x"})), 1)

    def test_a_list_is_compared_whole(self):
        self.assertEqual(self.problems([{"name": "a"}], [{"name": "a", "more": 1}]), [])
        self.assertEqual(len(self.problems([{"name": "a"}], [{"name": "a"}, {"name": "b"}])), 1)
        self.assertEqual(len(self.problems([1, 2], [2, 1])), 2)

    def test_true_is_not_one(self):
        self.assertEqual(len(self.problems({"isError": True}, {"isError": 1})), 1)
        self.assertEqual(len(self.problems({"count": 1}, {"count": True})), 1)
        self.assertEqual(self.problems({"score": 7}, {"score": 7.0}), [])

    def test_a_name_is_learned_once_and_must_stay_the_same(self):
        known = probe.Known()
        self.assertEqual(self.problems({"id": "{{request}}", "poll": "/pair/{{request}}"},
                                       {"id": "pr_ABC", "poll": "/pair/pr_ABC"}, known), [])
        self.assertEqual(known.values["request"], "pr_ABC")
        self.assertEqual(len(self.problems({"poll": "/pair/{{request}}"}, {"poll": "/pair/pr_XYZ"},
                                           known)), 1)
        self.assertEqual(known.fill({"path": "/pair/{{request}}"}), {"path": "/pair/pr_ABC"})

    def test_any_matches_without_learning_and_never_an_empty_text(self):
        known = probe.Known()
        self.assertEqual(self.problems("https://{{any}}/mcp", "https://localhost:1/mcp", known), [])
        self.assertNotIn("any", known.values)
        self.assertEqual(len(self.problems("{{any}}", "", known)), 1)
        self.assertEqual(len(self.problems("{{any}}", 5, known)), 1)

    def test_a_name_used_before_it_was_learned_is_the_fixture_s_fault(self):
        with self.assertRaises(probe.ProbeError):
            probe.Known().fill("Bearer {{read_token}}")

    def test_what_is_printed_hides_what_was_learned(self):
        known = probe.Known()
        secret = "pbt_" + "A" * 43
        known.values["read_token"] = secret
        problems = self.problems({"token": "wrong"}, {"token": secret}, known)
        self.assertEqual(len(problems), 1)
        self.assertNotIn(secret, problems[0])
        self.assertIn("{{read_token}}", problems[0])
        self.assertNotIn("pbt_B", known.hide("Bearer pbt_" + "B" * 43))


class Refusals(unittest.TestCase):
    def refused(self, *arguments):
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors), self.assertRaises(SystemExit) as stop:
            probe.parse_arguments(list(arguments))
        self.assertEqual(stop.exception.code, 2)
        return errors.getvalue()

    def test_only_this_computer(self):
        for address in ("192.168.1.20", "pocketbrain.local", "10.0.0.7", "example.com"):
            self.assertIn("only talks to this computer",
                          self.refused("--base", f"https://{address}:8765", "--pin", TEST_PIN))

    def test_no_plain_http_and_no_server_without_a_pin(self):
        self.assertIn("no plain HTTP", self.refused("--base", "http://127.0.0.1:8765",
                                                    "--pin", TEST_PIN))
        self.assertIn("needs --pin", self.refused("--base", "https://127.0.0.1:8765"))
        self.refused()  # neither a simulator nor a server

    def test_this_computer_is_accepted(self):
        for address in ("127.0.0.1", "localhost", "[::1]"):
            options = probe.parse_arguments(["--base", f"https://{address}:18765", "--pin", TEST_PIN])
            self.assertEqual(options.port, 18765)
            self.assertEqual(options.pin, TEST_PIN)
            self.assertFalse(options.with_refused_writes)


class ContractFiles(unittest.TestCase):
    def setUp(self):
        self.contract = load("contract.json")
        self.tools = {tool["name"]: tool for tool in self.contract["tools"]}

    def test_the_read_only_list_is_the_tools_marked_read_only(self):
        marked = [tool["name"] for tool in self.contract["tools"] if tool["read_only"]]
        self.assertEqual(self.contract["read_only_tools"], marked)
        self.assertEqual(len(self.contract["tools"]), 9)
        self.assertEqual(len(marked), 6)
        writing = sorted(name for name, tool in self.tools.items() if not tool["read_only"])
        self.assertEqual(sorted(self.contract["hub_first_version"]["never_calls"]), writing)
        self.assertEqual(probe.load_contract(CONTRACT)[0], set(marked))

    def test_no_read_only_tool_needs_write_and_every_writing_tool_does(self):
        for name, tool in self.tools.items():
            self.assertEqual("write" in tool["needs"], not tool["read_only"], name)
            self.assertIn(tool["listed_with"], tool["needs"], name)
            self.assertEqual(tool["inputSchema"]["type"], "object", name)
            self.assertIs(tool["inputSchema"]["additionalProperties"], False, name)

    def test_the_first_hub_asks_for_read_and_never_for_write(self):
        first = self.contract["hub_first_version"]
        self.assertEqual(first["asks_at_pairing"], ["read"])
        self.assertEqual(first["never_asks"], ["write"])

    def test_every_step_that_calls_a_writing_tool_is_marked_and_no_other(self):
        seen_writes = 0
        for name, fixture in fixtures():
            self.assertEqual(fixture["schema"], probe.FIXTURE_SCHEMA, name)
            self.assertIn(fixture["group"], ("protocol", "data"), name)
            for index, step in enumerate(fixture["steps"], 1):
                body = step["request"].get("body", {})
                tool = body.get("params", {}).get("name") if body.get("method") == "tools/call" else None
                writes = tool in self.tools and not self.tools[tool]["read_only"]
                self.assertEqual(bool(step.get("writes")), writes, f"{name} #{index}")
                seen_writes += writes
                if writes:  # the fixtures only ever show a write being refused
                    self.assertIs(step["response"]["body"]["result"]["isError"], True, f"{name} #{index}")
        self.assertEqual(seen_writes, 3)

    def test_no_fixture_asks_for_write_except_the_one_that_lists_every_tool(self):
        for name, fixture in fixtures():
            for step in fixture["steps"]:
                scopes = step["request"].get("body", {}).get("scopes", [])
                if "write" in scopes and step["response"]["status"] == 202:
                    approved = name.startswith("05-") or "refused_request" in json.dumps(step)
                    self.assertTrue(approved, name)
            if name.startswith("05-"):  # it holds the write permission: it must call no tool at all
                for step in fixture["steps"]:
                    self.assertNotEqual(step["request"].get("body", {}).get("method"), "tools/call")

    def test_nothing_secret_or_personal_in_the_files(self):
        token = re.compile(r"pbt_[A-Za-z0-9_-]{8,}")
        pin = re.compile(r"sha256//[A-Za-z0-9+/]{20,}")
        address = re.compile(r"\b(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\b")
        for path in [os.path.join(CONTRACT, "contract.json")] + sorted(
                glob.glob(os.path.join(CONTRACT, "fixtures", "*.json"))):
            with open(path, encoding="utf-8") as source:
                text = source.read()
            self.assertIsNone(token.search(text), path)
            self.assertIsNone(pin.search(text), path)
            self.assertIsNone(address.search(text), path)

    def test_a_tool_that_differs_from_the_contract_is_seen(self):
        listed = [{"name": tool["name"], "title": tool["title"], "description": tool["description"],
                   "inputSchema": tool["inputSchema"],
                   "annotations": {"readOnlyHint": tool["read_only"]}}
                  for tool in self.contract["tools"]]
        self.assertEqual(probe.tools_differences(listed, self.contract["tools"]), [])
        listed[7]["annotations"]["readOnlyHint"] = True  # pb_habit_log passed off as read-only
        self.assertEqual(len(probe.tools_differences(listed, self.contract["tools"])), 1)
        self.assertEqual(len(probe.tools_differences(listed[:-1], self.contract["tools"])), 1)


if __name__ == "__main__":
    unittest.main()
