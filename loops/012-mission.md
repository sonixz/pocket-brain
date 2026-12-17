# Loop 012 — Identity: say what Pocket Brain is, clearly and with some fun · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/012-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-012` · Repository: existing — inspect before changing · Size: medium

## Objective
Give the public repository an identity a visitor understands in a few seconds and wants to explore.
- Say what Pocket Brain is in one sentence and three ideas.
- Give it a voice and a look that fit the device: playful, clean, honest.
- Turn the README into a front page with images, and correct what it says about the state of the project.
- Let a visitor try the Pocket Habit screens in a browser without owning the reader.

The loop starts with a preview page showing two directions. The owner chooses; the branch carries the recommended one until he does.

## Context
- The README still says release candidate 1 and that the firmware has never run on a device. RC1 to RC4 have run on the owner's X4 Pro; RC5 is built and not installed.
- The README has no image. The repository holds about fifty screen images and a clickable simulator in tools/pbmock.
- The GitHub About section has a description and nothing else: no web site, no topics, no social preview image.
- GitHub shows the README of the main branch. Main is four stacked pull requests behind (#3 to #6), all waiting for the owner.
- VISION.md describes the notebook and the agents. It does not mention Pocket Habit, which is now what the owner uses every day.
- The companion drawn on the Today screen (a round face with a two-leaf sprout) is an original design of this project.
- Ubuntu and Ubuntu Sans fonts and a headless Chromium are available on the build machine.

## Request (user’s words)
> « Est-ce que ça vaudrait la peine de faire une bonne passe d'identité numérique sur notre repo pour commencer? Qu'est-ce que le Pocket Brain? […] J'aimerais ça vraiment être dynamique là-dedans, là, vraiment plus enjoué, plus clean, plus le fun. Tu comprends? » … « Ouais, vas-y, lance les travaux sur l'identité. Puis, on va commencer par ça. Puis après ça, on pourra lancer RC5 directement sur le device. »

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Nothing published may contain personal data: every image and every example uses made-up data.
- The page stays honest about the state of the project: what runs on a device, what is only built, and the risk of installing firmware.
- No cloud and no account: the site and the simulator ask nothing from the visitor and send nothing anywhere.

## Decisions
### Confirmed by the user — requirements
- **Identity first:** The documentation pass starts with the identity of the repository; RC5 goes on the device after. — The owner: « lance les travaux sur l'identité. Puis, on va commencer par ça. Puis après ça, on pourra lancer RC5 ».
- **Tone:** More dynamic, more playful, cleaner, more fun. — The owner: « vraiment plus enjoué, plus clean, plus le fun ».
- **Two directions, the owner chooses:** The loop shows two directions on a preview page before anything is final. — Asked in those words before the go; the owner answered « Ouais, vas-y ».

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Recommended direction:** The companion from the Today screen becomes the mark of the project; the look is one-bit black and white like the screen. — It ties the page to what the device really shows and it is our own drawing. Applied in the branch until the owner chooses.
- **The sentence:** A second brain that fits in your pocket and never pings you. — Shown to the owner in chat; he did not comment on the wording.
- **Three ideas:** Your day (Pocket Habit), your notes (Markdown on the card), your AI (MCP, approved on the device). — Pocket Habit is what gives a reason to pick the device up every day, so it comes first.
- **Site:** A landing page plus the simulator, deployed by a GitHub Pages workflow. — The owner asked earlier to post the prototype on the site. Pages is a repository setting: prepared, not enabled.

### Assumed — revisit if the environment says otherwise
- **Demo habits in public images:** Public images use a neutral demo set of bad habits. — The owner has not said whether the label Spice may be shown in public. A neutral set keeps the front page independent of that answer.

### Deferred — do not build now
- **Repository settings:** Description, topics, web site, social preview and Pages are left to the owner. — LOOP.md: never change remote repository settings.
- **Merging pull requests #3 to #6:** Not merged in this loop. — The owner has not answered. The new front page shows on GitHub only after they are merged.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- RC5 install on the X4 Pro and its device checks: waiting for the owner's go with the reader attached (docs/pre-flash-readiness.md, section 15).
- Real use of the RC5 screens on the reader: not run.
- Pull requests #3, #4, #5 and #6 wait for the owner's merge decision.
- Loops 008, 009 and 010 have no report file and no devlog page.
- RC4 and RC5 device tests of the habit tools with the owner.
- Open design questions for the owner, listed in docs/pocket-habit-ui.md and docs/pocket-habit.md.

## Scope
- A preview page for the owner with two identity directions: name treatment, sentence, the top of the README and the social card for each.
- A brand guide in docs/brand.md: what Pocket Brain is, the sentence, the three ideas, the voice with before and after examples, the visual rules, and the texts for the GitHub About section.
- Brand images in docs/brand/: the mark and the companion as SVG with light and dark versions, a social preview image of 1280 x 640, and a front image made of screens drawn by the firmware's own code.
- README.md rewritten as a front page: sentence, image, three ideas, screens, try it in a browser, where the project stands (what runs on a device, what is only built), how to install with the warnings kept, credits and licences.
- The developer detail now in the README moved to docs/development.md, unchanged in substance.
- A site: a landing page and the simulator, assembled by one command into build/site, checked in a real browser at phone and desktop widths.
- The simulator on the site asks no other host for anything: its font is served with the site or a local one is used.
- A GitHub Pages workflow prepared so the owner can turn the site on. It is not enabled by this loop.
- A way to draw the demo screens with a neutral set of habits, so the public images do not depend on the open question about one habit label.
- STATUS.md, BACKLOG.md, DECISIONS.md, the tracker, the devlog page and the report for this loop.

## Out of scope
- Any change to the settings of the GitHub repository: description, topics, web site, social preview, Pages. The texts and files are prepared; the owner applies them or authorises each one.
- Running anything on the reader: no upload, no reset, no serial port. RC5 is installed after this loop, on the owner's go for that exact step.
- Merging pull requests.
- Editing VISION.md. A wording that includes Pocket Habit is proposed for the owner in the brand guide.
- The deeper documentation pass: ARCHITECTURE.md for loops 005 to 010, the missing reports and devlog pages of loops 008 to 010, a full rewrite of STATUS.md.
- New screens in the reader's software and new screens in the simulator.
- A French README. Repository files stay in English.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the current README, VISION.md, PRODUCT.md and the simulator before writing anything. Check how GitHub renders images in light and dark themes.
- **Plan:** Write the sentence, the three ideas and the voice rules first; every page follows them.
- **Build:** Keep the safety warnings about installing firmware as serious as they are today.
- **Validate:** Open the README as rendered HTML and the site in a headless browser; look at the screenshots.
- **Document:** Record the identity as a proposed decision, not a confirmed one.

## Acceptance criteria
- [ ] Experience: A visitor who reads only the first screen of the README knows what the product is, sees it, and finds one link to try it.
- [ ] Experience: The simulator opens from one link and works with taps or clicks, without installing anything.
- [ ] Experience: On a phone, the site's first screen shows the name, the sentence and the device, without horizontal scrolling.
- [ ] Experience: The README reads well in GitHub's light and dark themes.
- [ ] Experience: The owner can choose between the two directions from one page, in under two minutes.
- [ ] The preview page shows two directions side by side and the owner can open it from one link.
- [ ] README.md states the real state of the project: RC4 runs on the device, RC5 is built and not installed, with the date.
- [ ] README.md shows at least one image above the first section and has one link to try the simulator.
- [ ] Every link and image path in README.md, docs/brand.md and docs/development.md resolves to a file in the repository or to a web address that was opened.
- [ ] The brand images are produced by a command in the repository, and the committed files match a fresh run.
- [ ] The front image is made of screens drawn by the firmware's own screen code, and the page says so; nothing is presented as a photo of the device.
- [ ] No public image or text contains personal data; the privacy scan and a manual search for the private words find nothing.
- [ ] The site is assembled by one command and opened in a real browser at 390 and 1280 pixels wide: no horizontal scrolling, the simulator answers taps.
- [ ] The site makes no request to another host, or the report names each one.
- [ ] make test, make lint, make format-check and make scan pass.
- [ ] No GitHub repository setting was changed and no device command was run.
- [ ] The decisions of this loop are recorded with their real status: proposed until the owner confirms.
- [ ] Real use: every form and main flow done in a real browser, as a user would (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/012-mission.md` and the report as `loops/012-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-012.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Fun can turn into overselling: the product is pre-alpha, has one user and runs on one reader model.
- The new front page is invisible on GitHub until the stacked pull requests reach main.
- An SVG mark can look wrong in GitHub's dark theme, or be blocked by GitHub's image proxy.
- The simulator page loads a font from Google Fonts: a public site would send visitors' addresses to another host.
- The simulator was written for the owner's design review; some of its side panel may confuse a first-time visitor.
- RC5 may change on the device after the first real use, which would date the screens shown.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/012-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-012"
}
```
