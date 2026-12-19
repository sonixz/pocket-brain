#!/usr/bin/env python3
"""Checks tools/pbprofile/check_schema.py: the strict reading of a profile's text and the
JSON Schema keywords it implements, then the profile contract's own files.

Run: python3 -I test/tools/test_check_schema.py
"""
import contextlib
import importlib.util
import io
import json
import os
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONTRACT = os.path.join(ROOT, "contracts", "pocket-habit-profile", "1")
SPEC = importlib.util.spec_from_file_location(
    "check_schema", os.path.join(ROOT, "tools", "pbprofile", "check_schema.py"))
judge = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(judge)


def reasons(schema, value):
    return judge.Checker(schema).check(value)


class StrictText(unittest.TestCase):
    def refused(self, data, word):
        with self.assertRaises(judge.Unreadable) as caught:
            judge.strict_load(data)
        self.assertIn(word, str(caught.exception))

    def test_plain_json_is_read(self):
        self.assertEqual(judge.strict_load(b' {"a": [1, -2, true, null, "\\u00e9"]}\n'),
                         {"a": [1, -2, True, None, "\u00e9"]})
        self.assertEqual(judge.strict_load("{\"a\": \"\u00e9\u20ac\"}".encode()), {"a": "\u00e9\u20ac"})

    def test_size(self):
        judge.strict_load(b"[" + b" " * (judge.MAX_BYTES - 2) + b"]")
        self.refused(b"[" + b" " * (judge.MAX_BYTES - 1) + b"]", "bytes")

    def test_what_is_not_json(self):
        for data in (b"", b"   ", b"{", b"{'a': 1}", b'{"a": 1,}', b'{"a": 01}', b'{"a": 1} x',
                     b'{"a": 1}{"a": 1}', b'{"a": 1} // note', b'{"a": .5}', b'{"a": +1}',
                     b'{"a": "\\x"}', b'{"a": "\t"}'):
            with self.subTest(data=data):
                self.refused(data, "not JSON")

    def test_constants_python_would_take(self):
        for data in (b'{"a": NaN}', b'{"a": Infinity}', b'{"a": -Infinity}'):
            with self.subTest(data=data):
                self.refused(data, "is not JSON")

    def test_utf8_and_byte_order_mark(self):
        self.refused(b'{"a": "\xff"}', "UTF-8")
        self.refused(b'{"a": "\xc3"}', "UTF-8")
        self.refused(b'{"a": "\xed\xa0\x80"}', "UTF-8")  # a surrogate
        self.refused(b'\xef\xbb\xbf{"a": 1}', "byte-order mark")

    def test_spaces_json_does_not_know(self):
        # JSON has four spaces: space, tab, line feed, carriage return. Nothing else may
        # stand around the document, whatever a lenient reader would strip.
        judge.strict_load(b' \t\r\n{"a": 1}\n\r\t ')
        for data in ("\u00a0{\"a\": 1}".encode(), b'{"a": 1}\x0c', b'\x0b{"a": 1}',
                     "{\"a\": 1}\u2028".encode(), b'{"a": 1}\x00'):
            with self.subTest(data=data):
                self.refused(data, "not JSON")

    def test_key_given_twice(self):
        self.refused(b'{"a": 1, "a": 2}', "twice")
        self.refused(b'{"b": {"a": 1, "a": 1}}', "twice")
        judge.strict_load(b'{"a": {"a": 1}, "b": {"a": 2}}')

    def test_key_with_an_escape(self):
        self.refused(b'{"\\u0061": 1}', "escape")
        self.refused(b'{"b": [{"i\\u0064": 1}]}', "escape")
        # An escape inside a value is JSON's business, not a key's.
        self.assertEqual(judge.strict_load(b'{"a": "b\\u0061\\n", "c": "\\\\"}'), {"a": "ba\n", "c": "\\"})
        self.assertEqual(judge.strict_load(b'{"a": "\\"", "b": 1}'), {"a": '"', "b": 1})

    def test_depth(self):
        def nested(levels):
            return ('{"n":' * levels + "1" + "}" * levels).encode()

        judge.strict_load(nested(judge.MAX_DEPTH))
        self.refused(nested(judge.MAX_DEPTH + 1), "nested")
        judge.strict_load(("[" * judge.MAX_DEPTH + "]" * judge.MAX_DEPTH).encode())
        self.refused(("[" * (judge.MAX_DEPTH + 1) + "]" * (judge.MAX_DEPTH + 1)).encode(), "nested")


class Keywords(unittest.TestCase):
    def test_type(self):
        for name, good, bad in (("object", {}, []), ("array", [], {}), ("string", "", 0),
                                ("integer", 0, "0"), ("boolean", False, 0), ("null", None, 0)):
            with self.subTest(type=name):
                self.assertEqual(reasons({"type": name}, good), [])
                self.assertEqual(len(reasons({"type": name}, bad)), 1)

    def test_integer_is_written_whole(self):
        # Stricter than JSON Schema itself, on purpose: 20.0 and 2e1 are not whole numbers
        # as written, and true is not 1.
        for value in (20.0, 2e1, True, False, "20", None):
            with self.subTest(value=value):
                self.assertTrue(reasons({"type": "integer"}, value))
        self.assertEqual(reasons({"type": "integer"}, -3), [])

    def test_const_and_enum_tell_true_from_one(self):
        self.assertEqual(reasons({"const": 1}, 1), [])
        self.assertTrue(reasons({"const": 1}, True))
        self.assertTrue(reasons({"const": True}, 1))
        self.assertTrue(reasons({"const": 28}, 28.0))
        self.assertEqual(reasons({"enum": ["good", "bad"]}, "bad"), [])
        self.assertTrue(reasons({"enum": ["good", "bad"]}, "Bad"))
        self.assertTrue(reasons({"enum": [0, 1]}, False))

    def test_text(self):
        schema = {"type": "string", "minLength": 1, "maxLength": 3, "pattern": "^[a-z]+$"}
        self.assertEqual(reasons(schema, "abc"), [])
        self.assertTrue(reasons(schema, ""))
        self.assertTrue(reasons(schema, "abcd"))
        self.assertTrue(reasons(schema, "aB"))
        # Length is in characters, not bytes.
        self.assertEqual(reasons({"maxLength": 3}, "\u00e9\u00e9\u00e9"), [])
        self.assertTrue(reasons({"maxLength": 3}, "\u00e9\u00e9\u00e9\u00e9"))

    def test_numbers(self):
        schema = {"type": "integer", "minimum": 0, "maximum": 960}
        self.assertEqual(reasons(schema, 0), [])
        self.assertEqual(reasons(schema, 960), [])
        self.assertTrue(reasons(schema, -1))
        self.assertTrue(reasons(schema, 961))

    def test_lists(self):
        schema = {"type": "array", "minItems": 1, "maxItems": 2, "uniqueItems": True,
                  "items": {"type": "string"}}
        self.assertEqual(reasons(schema, ["sat", "sun"]), [])
        self.assertTrue(reasons(schema, []))
        self.assertTrue(reasons(schema, ["a", "b", "c"]))
        self.assertTrue(reasons(schema, ["sat", "sat"]))
        self.assertEqual(reasons(schema, ["sat", 1]), ["[1]: must be of type string"])
        self.assertEqual(reasons({"uniqueItems": True}, [1, True]), [])  # 1 is not true
        self.assertTrue(reasons({"uniqueItems": True}, [{"a": 1, "b": 2}, {"b": 2, "a": 1}]))

    def test_objects(self):
        schema = {"type": "object", "required": ["a"], "additionalProperties": False,
                  "minProperties": 1, "properties": {"a": {"type": "integer"}, "b": {"type": "string"}}}
        self.assertEqual(reasons(schema, {"a": 1}), [])
        self.assertEqual(reasons(schema, {"a": 1, "b": "x"}), [])
        self.assertEqual(reasons(schema, {"b": "x"}), ["the document: `a` is missing"])
        self.assertEqual(reasons(schema, {"a": 1, "c": 2}), ["c: not a field of this format"])
        self.assertEqual(reasons(schema, {"a": None}), ["a: must be of type integer"])
        self.assertEqual(len(reasons(schema, {})), 2)  # `a` is missing, and too few fields
        open_schema = {"type": "object", "properties": {"a": {"type": "integer"}}}
        self.assertEqual(reasons(open_schema, {"a": 1, "anything": [1, {"deep": None}]}), [])

    def test_one_of_and_references(self):
        schema = {"$defs": {"key": {"type": "string", "pattern": "^[a-z]+$"}},
                  "type": "object",
                  "properties": {"habit": {"$ref": "#/$defs/key"}, "signal": {"enum": ["checkin"]}},
                  "oneOf": [{"required": ["habit"]}, {"required": ["signal"]}]}
        self.assertEqual(reasons(schema, {"habit": "reading"}), [])
        self.assertEqual(reasons(schema, {"signal": "checkin"}), [])
        self.assertEqual(len(reasons(schema, {"habit": "reading", "signal": "checkin"})), 1)
        self.assertEqual(len(reasons(schema, {})), 1)
        self.assertTrue(reasons(schema, {"habit": "Reading"}))
        # A path says where: a list index and a field name.
        nested = {"properties": {"goals": {"items": {"properties": {"n": {"type": "integer"}}}}}}
        self.assertEqual(reasons(nested, {"goals": [{"n": 1}, {"n": "2"}]}),
                         ["goals[1].n: must be of type integer"])

    def test_a_schema_it_cannot_judge_is_refused(self):
        # Silence would be a false « valid »: a keyword this checker does not implement
        # stops it before any profile is read.
        for schema in ({"exclusiveMinimum": 0}, {"properties": {"a": {"format": "date"}}},
                       {"items": {"anyOf": [{"type": "string"}]}}, {"type": "number"},
                       {"oneOf": [{"if": {}}]}, {"additionalProperties": {"type": "string"}},
                       {"$ref": "https://example.invalid/other.json"}, {"$ref": "#/$defs/missing"},
                       {"$defs": {"a": {"patternProperties": {}}}}, {"not": {}}, {"allOf": []},
                       {"multipleOf": 5}, {"dependentRequired": {}}, {"prefixItems": []}):
            with self.subTest(schema=schema):
                with self.assertRaises(judge.SchemaError):
                    judge.Checker(schema)
        with self.assertRaises(judge.SchemaError):
            judge.Checker([])
        judge.Checker({"$schema": "x", "$id": "y", "title": "t", "description": "d", "$defs": {}})


class TheContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.checker = judge.load_checker(CONTRACT)
        with open(os.path.join(CONTRACT, "expected.json"), encoding="utf-8") as source:
            cls.expected = json.load(source)

    def verdict(self, name):
        with open(os.path.join(CONTRACT, name), "rb") as source:
            return judge.verdict(self.checker, source.read())

    def test_every_example_is_judged_as_said(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            wrong = judge.run_expected(CONTRACT, self.checker)
        self.assertEqual(wrong, 0, out.getvalue())
        self.assertIn("0 difference(s)", out.getvalue())

    def test_the_three_words(self):
        self.assertEqual(self.verdict("examples/valid/everyday.json"), ("valid", []))
        found, why = self.verdict("examples/invalid/unknown-field.json")
        self.assertEqual(found, "invalid")
        self.assertTrue(why)
        found, why = self.verdict("examples/invalid/key-twice.json")
        self.assertEqual(found, "unreadable")
        self.assertIn("twice", why[0])

    def test_the_schema_is_not_the_whole_judge(self):
        # The contract says so file by file: these are refused by the C++ judge for a rule a
        # schema cannot say, and the schema alone lets them through.
        beyond = {name: entry["code"] for name, entry in self.expected["invalid"].items()
                  if entry["schema"] == "valid"}
        self.assertGreaterEqual(len(beyond), 20)
        for code in ("over_budget", "unreachable_days", "unknown_habit", "duplicate_target",
                     "wrong_kind", "bad_count", "bad_amount", "bad_minutes_each", "too_many_targets",
                     "duplicate_habit", "bad_habit"):
            self.assertIn(code, beyond.values())
        for name in beyond:
            self.assertEqual(self.verdict(name)[0], "valid", name)

    def test_every_example_has_a_verdict_and_a_reason(self):
        on_disk = {f"examples/{kind}/{name}" for kind in ("valid", "invalid")
                   for name in os.listdir(os.path.join(CONTRACT, "examples", kind))}
        said = set(self.expected["valid"]) | set(self.expected["invalid"])
        self.assertEqual(on_disk, said)
        for name, entry in self.expected["invalid"].items():
            self.assertIn(entry["schema"], ("valid", "invalid", "unreadable"), name)
            self.assertTrue(entry["code"] and entry["why"], name)
            self.assertEqual(entry["schema"] == "unreadable", entry["code"] in ("not_json", "too_large"),
                             name)

    def test_a_missing_verdict_is_a_difference(self):
        stray = os.path.join(CONTRACT, "examples", "valid", "zz-test-stray.json")
        try:
            with open(stray, "w", encoding="utf-8") as out:
                out.write("{}\n")
            with contextlib.redirect_stdout(io.StringIO()) as printed:
                wrong = judge.run_expected(CONTRACT, self.checker)
        finally:
            os.remove(stray)
        self.assertEqual(wrong, 1)
        self.assertIn("NO VERDICT  examples/valid/zz-test-stray.json", printed.getvalue())

    def test_command_line(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(judge.main([CONTRACT]), 0)
            self.assertEqual(judge.main([CONTRACT, os.path.join(CONTRACT, "examples/valid/minimal.json")]), 0)
            self.assertEqual(
                judge.main([CONTRACT, os.path.join(CONTRACT, "examples/invalid/fraction.json")]), 1)
            self.assertEqual(judge.main([CONTRACT, os.path.join(CONTRACT, "no-such-file.json")]), 1)
            self.assertEqual(judge.main([]), 2)
        self.assertIn("cannot read", out.getvalue())
        with contextlib.redirect_stderr(io.StringIO()) as errors:
            self.assertEqual(judge.main([os.path.join(CONTRACT, "examples")]), 2)
        self.assertIn("the schema cannot be used", errors.getvalue())

    def test_the_profile_in_the_mcp_fixture(self):
        fixture = os.path.join(ROOT, "contracts", "reader-mcp", "1", "fixtures", "04-habits-read-only.json")
        with open(fixture, encoding="utf-8") as source:
            card = json.load(source)["card"]
        profiles = {path: text for path, text in card.items() if path.startswith("Areas/Habits/profiles/")}
        self.assertEqual(len(profiles), 1)
        for text in profiles.values():
            self.assertEqual(judge.verdict(self.checker, text.encode()), ("valid", []))


if __name__ == "__main__":
    unittest.main()
