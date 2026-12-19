#!/usr/bin/env python3
"""Reads a Pocket Habit profile as text, then checks it against schema.json.

A second judge, independent of the C++ one in lib/pb_profile, for the half of the
rules a JSON Schema can state. Python's standard library only.

    python3 -I tools/pbprofile/check_schema.py contracts/pocket-habit-profile/1            # the contract's examples
    python3 -I tools/pbprofile/check_schema.py contracts/pocket-habit-profile/1 FILE...    # files of your own

For each file one word:
  unreadable   refused as text, before any schema: over 8,192 bytes, not UTF-8, not strict
               JSON, a key given twice or written with an escape, nested too deep;
  invalid      readable, and the schema refuses it (the first reasons are printed);
  valid        the schema accepts it. The rules that compare two fields are not in a
               schema: only `pbprofile check` (C++) says whether a profile is accepted.

The schema may only use the keywords this file implements: an unknown keyword is an
error, never a rule silently skipped.
"""
import json
import os
import re
import sys

MAX_BYTES = 8192
MAX_DEPTH = 8
ANNOTATIONS = {"$schema", "$id", "title", "description", "$defs"}
STRING_TOKEN = re.compile(r'"(?:[^"\\]|\\.)*"')


class Unreadable(Exception):
    """The bytes are not a text this format accepts."""


class SchemaError(Exception):
    """The schema itself cannot be used."""


def _pairs(pairs):
    seen = {}
    for key, value in pairs:
        if key in seen:
            raise Unreadable(f"the key {key!r} is given twice in one object")
        seen[key] = value
    return seen


def _constant(name):
    raise Unreadable(f"{name} is not JSON")


def _depth(value):
    if isinstance(value, dict):
        return 1 + max((_depth(item) for item in value.values()), default=0)
    if isinstance(value, list):
        return 1 + max((_depth(item) for item in value), default=0)
    return 0


def strict_load(data):
    """The document, or Unreadable. Mirrors the strict reading of lib/pb_profile."""
    if len(data) > MAX_BYTES:
        raise Unreadable(f"{len(data)} bytes: a profile is at most {MAX_BYTES}")
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as error:
        raise Unreadable("the text is not UTF-8") from error
    if text.startswith("\ufeff"):
        raise Unreadable("a byte-order mark comes before the document")
    try:
        document = json.loads(text, object_pairs_hook=_pairs, parse_constant=_constant)
    except (ValueError, RecursionError) as error:
        raise Unreadable(f"not JSON: {error}") from error
    # A key written with an escape: the tokens are exact because the text is valid JSON.
    for token in STRING_TOKEN.finditer(text):
        after = text[token.end():].lstrip(" \t\n\r")
        if after.startswith(":") and "\\" in token.group():
            raise Unreadable("a key is written with an escape")
    if _depth(document) > MAX_DEPTH:
        raise Unreadable(f"nested deeper than {MAX_DEPTH} levels")
    return document


def _is_type(value, name):
    if name == "object":
        return isinstance(value, dict)
    if name == "array":
        return isinstance(value, list)
    if name == "string":
        return isinstance(value, str)
    if name == "integer":  # written without a fraction or an exponent: Python then gives an int
        return type(value) is int  # noqa: E721  (a bool is not an integer here)
    if name == "boolean":
        return isinstance(value, bool)
    if name == "null":
        return value is None
    raise SchemaError(f"type {name!r} is not one this checker knows")


def _same(left, right):
    """Equality of two values as they are written: true is not 1, and 28.0 is not 28."""
    return json.dumps(left, sort_keys=True) == json.dumps(right, sort_keys=True)


class Checker:
    def __init__(self, schema):
        self.root = schema
        self.walk(schema)

    def resolve(self, reference):
        if not reference.startswith("#/"):
            raise SchemaError(f"$ref {reference!r}: only references inside the schema")
        node = self.root
        for part in reference[2:].split("/"):
            if not isinstance(node, dict) or part not in node:
                raise SchemaError(f"$ref {reference!r} leads nowhere")
            node = node[part]
        return node

    def walk(self, schema):
        """Refuses a schema that uses a keyword check() does not implement."""
        if not isinstance(schema, dict):
            raise SchemaError("a schema must be an object")
        for keyword, value in schema.items():
            if keyword in ANNOTATIONS:
                if keyword == "$defs":
                    for sub in value.values():
                        self.walk(sub)
            elif keyword == "$ref":
                self.resolve(value)
            elif keyword == "properties":
                for sub in value.values():
                    self.walk(sub)
            elif keyword == "items":
                self.walk(value)
            elif keyword == "oneOf":
                for sub in value:
                    self.walk(sub)
            elif keyword == "additionalProperties":
                if not isinstance(value, bool):
                    raise SchemaError("additionalProperties: only true or false")
            elif keyword == "pattern":
                re.compile(value)
            elif keyword == "type":
                _is_type(None, value)
            elif keyword not in ("const", "enum", "required", "minItems", "maxItems", "uniqueItems",
                                 "minLength", "maxLength", "minimum", "maximum", "minProperties"):
                raise SchemaError(f"keyword {keyword!r} is not one this checker knows")

    def check(self, value, schema=None, where=""):
        """The reasons `value` does not match; empty when it does."""
        schema = self.root if schema is None else schema
        problems = []
        here = where or "the document"
        if "$ref" in schema:
            problems += self.check(value, self.resolve(schema["$ref"]), where)
        if "type" in schema and not _is_type(value, schema["type"]):
            return problems + [f"{here}: must be of type {schema['type']}"]
        if "const" in schema and not _same(value, schema["const"]):
            problems.append(f"{here}: must be {json.dumps(schema['const'])}")
        if "enum" in schema and not any(_same(value, item) for item in schema["enum"]):
            problems.append(f"{here}: must be one of {json.dumps(schema['enum'])}")
        if isinstance(value, str):
            if len(value) < schema.get("minLength", 0) or len(value) > schema.get("maxLength", len(value)):
                problems.append(f"{here}: wrong length")
            if "pattern" in schema and re.search(schema["pattern"], value) is None:
                problems.append(f"{here}: does not match {schema['pattern']}")
        if type(value) is int:  # noqa: E721
            if value < schema.get("minimum", value) or value > schema.get("maximum", value):
                problems.append(f"{here}: out of range")
        if isinstance(value, list):
            if len(value) < schema.get("minItems", 0) or len(value) > schema.get("maxItems", len(value)):
                problems.append(f"{here}: wrong number of items")
            if schema.get("uniqueItems") and any(_same(a, b) for i, a in enumerate(value)
                                                 for b in value[:i]):
                problems.append(f"{here}: an item is given twice")
            if "items" in schema:
                for index, item in enumerate(value):
                    problems += self.check(item, schema["items"], f"{where}[{index}]")
        if isinstance(value, dict):
            properties = schema.get("properties", {})
            for name in schema.get("required", []):
                if name not in value:
                    problems.append(f"{here}: `{name}` is missing")
            if len(value) < schema.get("minProperties", 0):
                problems.append(f"{here}: too few fields")
            for name, item in value.items():
                path = f"{where}.{name}" if where else name
                if name in properties:
                    problems += self.check(item, properties[name], path)
                elif schema.get("additionalProperties") is False:
                    problems.append(f"{path}: not a field of this format")
        if "oneOf" in schema:
            matching = sum(1 for sub in schema["oneOf"] if not self.check(value, sub, where))
            if matching != 1:
                problems.append(f"{here}: must match exactly one of {len(schema['oneOf'])} cases, "
                                f"matches {matching}")
        return problems


def verdict(checker, data):
    """('valid' | 'invalid' | 'unreadable', reasons)."""
    try:
        document = strict_load(data)
    except Unreadable as error:
        return "unreadable", [str(error)]
    problems = checker.check(document)
    return ("invalid", problems) if problems else ("valid", [])


def load_checker(contract):
    with open(os.path.join(contract, "schema.json"), encoding="utf-8") as source:
        return Checker(json.load(source))


def run_expected(contract, checker):
    """Every example against the word expected.json gives it. Returns the number of surprises."""
    with open(os.path.join(contract, "expected.json"), encoding="utf-8") as source:
        expected = json.load(source)
    cases = [(name, "valid") for name in expected["valid"]]
    cases += [(name, entry["schema"]) for name, entry in expected["invalid"].items()]
    wrong = 0
    for name, said in cases:
        with open(os.path.join(contract, name), "rb") as source:
            found, reasons = verdict(checker, source.read())
        if found != said:
            wrong += 1
            print(f"DIFFERS  {name}: said {said}, found {found}  {'; '.join(reasons[:2])}")
    on_disk = {os.path.join(folder, name).replace(os.sep, "/")
               for folder in ("examples/valid", "examples/invalid")
               for name in os.listdir(os.path.join(contract, folder))}
    for name in sorted(on_disk - {name for name, _ in cases}):
        wrong += 1
        print(f"NO VERDICT  {name}")
    print(f"schema: {len(cases)} example(s) read, {wrong} difference(s)")
    return wrong


def main(arguments):
    if not arguments or arguments[0] in ("-h", "--help"):
        print(__doc__)
        return 2
    contract, files = arguments[0], arguments[1:]
    try:
        checker = load_checker(contract)
    except (OSError, ValueError, SchemaError, re.error) as error:
        print(f"check_schema: the schema cannot be used: {error}", file=sys.stderr)
        return 2
    if not files:
        return 1 if run_expected(contract, checker) else 0
    worst = 0
    for name in files:
        try:
            with open(name, "rb") as source:
                found, reasons = verdict(checker, source.read())
        except OSError as error:
            print(f"cannot read {name}: {error}")
            worst = 1
            continue
        print(f"{found:<10} {name}")
        for reason in reasons[:8]:
            print(f"  {reason}")
        worst = max(worst, 0 if found == "valid" else 1)
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
