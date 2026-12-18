# Contributing

Thank you for your interest. Pocket Brain is pre-alpha and moves in reviewed loops (see [LOOP.md](LOOP.md)).

## Workflow

1. Fork, then create a branch from `main` (`feat/...`, `fix/...`, `docs/...`).
2. Run `make format lint test scan` before you push. All must pass.
3. Open a pull request. Describe what changed and how you tested it.
4. One maintainer review is required before merging.

## Commit messages: Conventional Commits

`<type>(<optional scope>): <summary>`. Types: `feat`, `fix`, `docs`, `test`, `refactor`, `build`, `ci`, `chore`. Example: `feat(core): reject hidden folders in note paths`.

## Never commit

- Secrets, tokens, keys, Wi-Fi credentials or tunnel configs.
- Flash dumps, firmware images, eFuse summaries or serial logs from a real device.
- Personal notes, books (EPUB, PDF…) or Calibre libraries. Tests use synthetic files in `test/fixtures/`.
- Hardware identifiers: MAC addresses, USB serial numbers, Windows device instance paths.

`make scan` and CI check for these. If you find one already committed, report it privately (see [SECURITY.md](SECURITY.md)).

## Hardware changes

Pull requests must not add code or scripts that flash, erase, burn eFuses, unlock or reset a device without an explicit, documented, user-confirmed step and a tested recovery path.

## Recommended branch protection (for maintainers)

Protect `main`: require a pull request, one approval, the `ci` workflow passing, and linear history. Disallow force pushes. These settings are changed by the maintainer in GitHub, not by tooling in this repository.

## Code style

C++17, `clang-format` (Google style, 100 columns), no exceptions or RTTI required by the core, no heap work without a bound. Every public function of `lib/pb_core` has unit tests in `test/host/`.

Python (the Desktop Hub in `hub/`): Python 3.10+, standard library only at run time, `ruff format` (110 columns), `ruff check` and `mypy --strict` with zero findings (`make hub-format-check hub-lint`). Every module has tests in `hub/tests/`; `test_safety.py` must keep passing: no import that can run a program or reach a device without a decision recorded in DECISIONS.md.
