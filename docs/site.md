# The project site · Pocket Brain

A small static site: one landing page, the Pocket Habit simulator, the brand images and the devlog. It has no build tool, no tracker and no cookie, and it loads nothing from another host.

> **State on 2026-12-17:** the site is online at **<https://sonixz.github.io/pocket-brain/>**. The owner gave the go that day: GitHub Pages was turned on and the workflow ran once, from `main`.

## Build it and look at it

```sh
make site                                        # assembles build/site
python3 -m http.server 8000 --directory build/site --bind 127.0.0.1
# then open http://127.0.0.1:8000/
```

Opening `build/site/index.html` straight from the disk also works. This was checked in Chromium only; another browser may refuse the frame that holds the live simulator, and then the page shows a still image instead.

## What is in it

| Address | Comes from | What it is |
|---|---|---|
| `index.html` | [site/index.html](../site/index.html) | The landing page. The reader drawn in its first screen holds the live simulator: a visitor can tap it. |
| `sim/` | [tools/pbmock/](../tools/pbmock/) | The Pocket Habit simulator and its typeface. |
| `brand/` | [docs/brand/](brand/) | The mark, the demo screens and the link-preview image ([brand.md](brand.md)). |
| `devlog/` | [devlog/](../devlog/) | One page per loop. |

`tools/site/build.sh` copies these and changes three things on the way:

- **The simulator shows the neutral demo habits.** The page gets a `data-demo` attribute; see [brand.md](brand.md) for why.
- **The devlog pages are adapted.** They were written to be read from the repository. On the site, their screen images come from the demo set in `brand/screens/`, and their links to documents go to the repository on GitHub (`REPO_URL` changes the address).
- **The link-preview image gets a full address** when `SITE_URL` is set, because sites that show previews need one.

The script then checks the result and fails in two cases:

- **A page loads something from another host:** a script, a style sheet, a font, an image or a frame. Links a visitor clicks are allowed.
- **A page points to a file that is not in the site.**

CI runs `make site` on every pull request.

## Put a new version online

The site does not follow the repository by itself. When a change to the landing page, the simulator or the devlog has reached `main`:

- **Actions → site → Run workflow**, on the `main` branch. The job that publishes refuses any other branch.

The workflow is [.github/workflows/pages.yml](../.github/workflows/pages.yml). It starts only by hand: the owner decides when the site changes.

- Its token can only read the repository; the publishing job alone gets the right to write to Pages.
- Its four actions are pinned to a commit, and Dependabot proposes their updates.

### How it was turned on, 2026-12-17

1. The workflow reached `main` with the pull request of Loop 012. GitHub offers « Run workflow » only for a workflow file that is on the default branch.
2. GitHub Pages was turned on with **Source: GitHub Actions** (Settings → Pages → Build and deployment).
3. The workflow was started once on `main`: run 50095354034, both jobs succeeded.

Still to do: put the site's address in the repository's About box ([brand.md](brand.md)).

## What was checked

On 2026-12-17, with the site served from `build/site` on 127.0.0.1 and opened in headless Chromium at 390 and 1280 pixels wide:

- no request to any other host, no failed request, no error in the console;
- no horizontal scrolling on the landing page, the simulator page, the devlog index and its ten pages; every image of the devlog pages loads;
- a tap on the **+10** of the Break tile changes the screen, both in the reader on the landing page and on the simulator page;
- the simulator's typeface is loaded from the site;
- opened straight from the disk, without a server, the landing page still shows the live simulator and answers a click.

The same day, the same checks on the site online, at `https://sonixz.github.io/pocket-brain/`, at 390 and 1280 pixels: the same results. The link-preview image is served with a full address. Both screenshots were looked at.

Not checked: a real phone, Safari and Firefox.
