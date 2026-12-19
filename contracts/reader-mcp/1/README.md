# Reader MCP contract, version 1

What a program on the owner's network can rely on when it talks to the MCP server of a Pocket Brain reader. Written for Pocket Hub's « MCP / My device » section (Loop 025) and its interface (Loop 027). The audit behind it, with what was measured on a reader and what never ran on one, is [docs/reader-mcp.md](../../../docs/reader-mcp.md).

| File | What it is |
|---|---|
| `contract.json` | The facts: transport, how to find the reader, endpoints, protocol, pairing, permissions, the nine tools with their real descriptions and input schemas, limits, availability, the states a client can be in, known defects, and what the Hub's first version may do (`hub_first_version`). |
| `fixtures/*.json` | Six scripted exchanges with the exact answers of the reader's code. Format `pocket-brain-reader-mcp-fixture/1`. |

## The rule for the first Hub version

Read-only. Ask for `read` at pairing (`habits` only when the owner ticks it), never for `write`. Call only the tools named in `read_only_tools`, and check `readOnlyHint` in the reader's answer as well. Writes come later and only after the owner's separate approval. The reader enforces this on its side: a token without `write` cannot write whatever the client sends (fixtures 02 and 04).

## Replaying the fixtures

```sh
make e2e                     # builds the simulator, then replays everything (and the two older suites)
bash test/e2e/reader_mcp_contract.sh build/host/pbsim
python3 -I test/e2e/reader_mcp_contract.py --pbsim build/host/pbsim            # as a read-only client
python3 -I test/e2e/reader_mcp_contract.py --pbsim build/host/pbsim --with-refused-writes
```

The probe is Python's standard library only. It pins the server's key before it sends a byte, prints learned values by name only (never a token or a code), and talks to this computer only: it is a tool for the simulator and for mocks, not a client for a reader.

A mock of the reader (for a client's own tests) can be checked against the same fixtures:

```sh
python3 -I test/e2e/reader_mcp_contract.py --base https://127.0.0.1:18765 --pin 'sha256//…' \
    --device-cmd ./my-mock-device --group protocol
```

`--device-cmd` is called with `pair`, `approve`, `deny` or `revoke:<token id>`, the things the owner does on the reader; for `pair` its last printed line is the pairing code. `--group protocol` leaves out the fixtures that need the notebook's own answers (search scores, habit history), which only the reader's code gives.

## Fixture format

Same conventions as `test/fixtures/portal-api/` ([docs/web-portal-api.md](../../../docs/web-portal-api.md), section 8):

- `card`: the notes on the SD card before the first step. `clock`: the reader's local time for the whole fixture.
- `steps[]`: `note`, optional `device` (the owner's actions, done before the request), `request` (`method`, `path`, `headers`, `body` or `body_text` or `body_fill`), `response` (`status`, `headers`, `body`).
- `{{name}}` in a response learns a value (a code, a token, a request id); in a later request or response it stands for that value. `{{any}}` matches any non-empty text and learns nothing. `{{pin}}` is the pin of the key the server presented.
- An object in an expected body may be a subset of the answer; a list must match item for item; `"$absent": ["field"]` says a field must not be there; a header given as `null` must be absent.
- `"writes": true` marks a step that calls a tool able to write, always to show the refusal. A read-only client never sends these, and the probe skips them unless `--with-refused-writes` is given.
- `"tools_as_contract": true` compares each listed tool with `contract.json`: title, description, input schema, hint.
- `group`: `protocol` (any faithful mock can answer) or `data` (needs the reader's own code).

## When this contract changes

A change the reader's code makes to an answer fails `make e2e`. A new tool, or a changed description, fails fixture 05. Version 1 stays as it is once a client is built on it: a breaking change is `contracts/reader-mcp/2/`.
