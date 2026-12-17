# Brand · Pocket Brain

How the project introduces itself: what it says, how it sounds and what it looks like. One page, so that the README, the site and the screens tell the same story.

> **Status on 2026-12-17 (D-033).** The owner asked for an identity that is « plus enjoué, plus clean, plus le fun » and was shown two directions. This page describes direction A; direction B is kept at the end.
>
> - **The look and the mark:** liked by the owner in his own words the same day (« j'adore l'identité », « le petit avatar, j'adore ça »). Taken as his choice of direction A unless he says otherwise.
> - **The sentence:** chosen by the owner the same day, after he questioned « second brain ». See [How the sentence was chosen](#how-the-sentence-was-chosen).

## What Pocket Brain is

**Your life dashboard, in your pocket. No cloud, no pings.**

Pocket Brain turns a small e-ink reader into a daily check-in, a habit log and a notebook your AI agents can read. Everything is plain Markdown on a memory card. No account to create.

Three ideas, always in this order:

| Idea | In one line | What stands behind it |
|---|---|---|
| **Your day** | Check in, log a habit in one tap, look back. | Pocket Habit: the Today page, routines, sessions, trends ([pocket-habit.md](pocket-habit.md)). |
| **Your notes** | Markdown files on a card you own. | PARA folders on the microSD card, readable without the device. |
| **Your AI** | Agents come in only when you say so. | An MCP server on the reader, over your Wi-Fi; each agent is approved on the device and can be revoked there. |

« Your day » comes first because it is the reason to pick the device up every day. The notebook and the agents are what make it more than a habit tracker.

This serves the promise in [VISION.md](../VISION.md): *Your notes, in your pocket, in plain files, reachable by your own AI only when you allow it.* It does not replace it.

### How the sentence was chosen

The first proposal was *A second brain that fits in your pocket and never pings you.* On 2026-12-17 the owner asked: « Je me demande si c'est vraiment un second brain ». The question is fair.

- **What the words usually mean.** A « second brain » is a personal system to capture, organise and find knowledge again. The notebook and the agents fit that.
- **What the device is used for every day.** A morning check-in, habits logged in one tap and their trends: the day, more than knowledge.

The name **Pocket Brain** stays. Four sentences were put in front of the owner, and he took the third: « Pour la bannière, […] pour le hero, j'aurais pris la troisième. »

| | Sentence | What it says |
|---|---|---|
| 1 | A second brain that fits in your pocket and never pings you. | The first proposal. It promises a knowledge system. |
| 2 | A pocket companion that remembers your day and never pings you. | The agent's recommendation. It puts the day and the companion first. |
| **3** | **Your life dashboard, in your pocket. No cloud, no pings.** | **Chosen.** The owner's own words for the product: « un dashboard de vie ». |
| 4 | The pocket side of your second brain. | True for someone who already has a second brain elsewhere. |

The README, the site and the link-preview card carry sentence 3. The line under it was reworded so that it does not repeat the headline. « second-brain » is still proposed as a topic of the repository, so that people who look for one find it; that is the owner's call.

## Voice

Write as one person talking to another across a table.

- **Short sentences. Say « you ».** One idea per sentence.
- **Show, then tell.** An image or an example first, the explanation after.
- **Playful, never cute.** One light line per screen is plenty: « It just sits there and remembers. »
- **Honest about the state.** Pre-alpha, one user, one reader model. Say what runs on a device and what is only built.
- **Serious about risk.** Warnings about installing firmware are plain and are never softened by a joke.
- **No hype words.** No « revolutionary », no « seamless », no « AI-powered ». The device has no AI in it.
- **Plain words for plain things.** « memory card », « reader », « take its key back ». A technical term appears once, where a developer needs it.

| Instead of | Write |
|---|---|
| Pocket Brain is an open-source firmware project for the Xteink X4 Pro e-ink reader (ESP32-S3), built on top of CrossPoint Reader. | Pocket Brain turns a small e-ink reader into a daily check-in, a habit log and a notebook your AI agents can read. |
| Notes live as plain Markdown files on the microSD card, organised with the PARA method. | Everything is a Markdown file in folders on the memory card. Pull the card out and read it anywhere. |
| Each agent has its own revocable token that you approve on the device. | You approve each agent on the device, and you can take its key back there. |
| The firmware has never been uploaded or run on a device. | Release candidate 5 is on one reader, and its user says it works well. |
| Do not flash. | Writing firmware can leave a reader unusable. Make a full backup first and test that you can restore it. |

## The look

The identity is the screen itself: one bit, black on e-ink paper.

### The mark

![The Pocket Brain mark on a square of e-ink paper](brand/icon.svg)

The mark is the companion of the Pocket Habit screens: a round face with a two-leaf sprout. It is this project's own drawing. On the reader its leaves and its smile follow the day's readiness; the mark shows it on a good day.

| File | Use |
|---|---|
| [brand/mark-light.svg](brand/mark-light.svg) | On a light page. |
| [brand/mark-dark.svg](brand/mark-dark.svg) | On a dark page. |
| [brand/icon.svg](brand/icon.svg) | The site's icon: the mark on a square of paper. |

Rules: keep its proportions, keep clear space of half its width around it, never recolour it beyond ink and light, never add a second face.

### Colours

| Name | Value | Where it comes from |
|---|---|---|
| Ink | `#202020` | The panel's black, as `tools/pbshots` draws it. |
| Paper | `#dedede` | The panel's white. |
| Page | `#efeeea` | The background of the site and of the images. |
| Body | `#f7f7f5` | The reader's case in the drawings. |
| Shade | `#bcbbb6` | The drawn shadow. |

There is no accent colour. The third tone is the panel's grey: a checkerboard of ink and paper, used as a band between sections.

### Type

The Ubuntu typeface, close to what the reader shows. It is in [tools/pbmock/fonts/](../tools/pbmock/fonts/), unmodified, under the Ubuntu Font Licence 1.0. The README uses GitHub's own type.

### The drawn reader

Screens are shown inside a line drawing of a reader: a rounded body, a screen and two side keys. It is a drawing on purpose. It never pretends to be a photo of a device.

## Pocket Hub (proposed, Loop 015)

Pocket Hub is the page on the owner's computer ([hub/README.md](../hub/README.md)). It takes the identity above as it is, and adds what a dashboard needs and the identity did not have. **Everything in this section was proposed in Loop 015 (D-038). The owner confirmed the style on 2026-12-17 (« j'aime le style, c'est bon ») and wants its display worked on further; none of it is an official mark.**

![Pocket Hub's Home section in the light theme](../devlog/img/loop-015/home-1280.png)

| Taken as it is | Where it comes from |
|---|---|
| The mark, with the same numbers | `docs/brand/mark-light.svg`; a test compares the page's drawing with it |
| Ink, paper, page, body and shade, and their dark counterparts | [Colours](#colours) and the site's stylesheet |
| Ubuntu, served by the Hub itself | [Type](#type); the same file as `tools/pbmock/fonts/` |
| The reader drawn in lines | [The drawn reader](#the-drawn-reader) |
| The voice | [Voice](#voice): « you », short sentences, the state said plainly |

| Added for the Hub (D-038) | What it is |
|---|---|
| The lockup | The mark, « Pocket Hub » in bold, and « Pocket Brain, on your computer » under it. Set in type: it is not a wordmark, and Pocket Brain still has none. |
| Three signs, no colour | **Checkerboard = simulated.** **Dashed line = not built.** **Solid ink = real and working.** The checkerboard is the grey an e-ink screen makes out of ink and paper, so the sign for « this is not a real reader » is the reader's own texture. |
| Cards | A 3-pixel ink border and round corners. A simulated card or reader casts a checkerboard shadow; the Hub's own card casts a solid one. |
| Twenty line icons | Drawn for this page in the stroke of the mark: home, reader, chip, archive box, speech bubble, sliders and the small signs (check, warning, lock, clock…). |
| The companion's moods | The same face with the numbers the reader's code uses (`lib/pb_ui/src/painter.cpp`): asleep where the assistant is not built, low on the page that has lost its key. |

What the Hub's page may claim follows the rule of the images below, and goes further: it never says a reader was found, connected or recognised. A test reads every sentence of the page, in both languages, for those words.

## Images, and what they may claim

| File | What it is | Made by |
|---|---|---|
| [brand/screens/](brand/screens/) | Ten Pocket Habit screens, 480 × 800. Five are used by the README and the site; the others replace the Loop 011 images in the site's copy of the devlog. | `pbshots --demo`: the firmware's own screen code, on a computer. |
| [brand/hero.png](brand/hero.png) | The README's front image: three screens on drawn readers. | A headless browser, from `tools/brand/hero.html`. |
| [brand/social-preview.png](brand/social-preview.png) | The link-preview card, 1280 × 640. | A headless browser, from `tools/brand/social.html`. |

`make brand` redraws all of them. On the machine that made them, a second run gives the same bytes.

- **Every screen shown is drawn by the code the firmware runs.** Captions say so, and say that the data is made up.
- **No image is called a photo** until one is taken of a real device.
- **The demo shows a neutral list of habits to watch.** One of the four usual habits has a label that belongs to its user. The public pages replace it by a plain example, « Sweets », through the configuration the product already has. The site's simulator does the same with a `data-demo` attribute. The firmware and the simulator in the repository are unchanged.
- **The simulator is the design prototype.** It is one step ahead of the firmware, and the pages say it.

## The GitHub About box

These are settings of the repository. They are prepared here and changed only on the owner's go, which he gave on 2026-12-17. Where each one stands is in the table below.

- **Description:** `A life dashboard in your pocket: an e-ink device for your daily check-in, your habits and a notebook your AI agents can read. Local-first, plain Markdown, MCP.`
- **Website:** `https://sonixz.github.io/pocket-brain/` ([site.md](site.md)).
- **Topics** (GitHub allows 20; these 16 were chosen on what people already use):

  | Topic | Public repositories using it | Why |
  |---|---|---|
  | `e-ink`, `e-paper`, `ereader` | 1 654 · 706 · 557 | What the device is. |
  | `xteink`, `crosspoint` | 152 · 70 | Small, and exactly the people who own this reader or run this firmware. |
  | `esp32`, `esp32-s3`, `firmware`, `platformio` | 34 238 · 5 274 · 9 636 · 6 123 | How it is built. |
  | `habit-tracker`, `quantified-self` | 2 900 · 817 | Your day. |
  | `markdown`, `local-first`, `second-brain` | 51 483 · 43 980 · 3 228 | Your notes. « second-brain » is no longer in the sentence; as a topic it still helps people who look for one. |
  | `mcp`, `mcp-server` | 157 315 · 57 622 | Your AI. |

  Counts read from GitHub's search on 2026-12-17. They say how many repositories carry a topic, which is a hint of how often it is browsed, not a measure of visitors. `life-dashboard` (27) and `para-method` (93) were left out as too small to help.
- **Social preview:** upload [brand/social-preview.png](brand/social-preview.png) (Settings → General → Social preview).

GitHub has no categories for a repository: the topics are its tags, and the description, the website and the image are the rest of what a visitor sees before the README.

### What a visitor sees, 2026-12-17

| Place | Before the owner's go | After it, the same day |
|---|---|---|
| Front page | The old README: `main` was 21 commits behind | **The new front page.** Pull requests #3 to #7 are merged. Opened on github.com in light and in dark: every image loads and the mark follows the theme |
| Description | « Open-source local-first E Ink knowledge device for humans and AI agents » | **Applied** |
| Topics | None | **Applied:** the 16 above. GitHub first answered with a server error (500), through both of its interfaces; the same request went through a few minutes later |
| Website | None | Not set yet |
| Link preview | GitHub's automatic card | Not uploaded yet |
| Site | Not online: GitHub Pages was off | **Online** at `https://sonixz.github.io/pocket-brain/` |
| Releases | None | None. One when RC5 has been checked on a reader (the owner's call) |
| Wiki and Projects | Turned on, unused: the wiki holds no page | Unchanged |
| Community files | Licence, contributing guide, security policy. No code of conduct, no issue or pull request template: GitHub's community profile gives 71% | Unchanged; for a later loop |

### The steps, in order

Each one is the owner's decision.

1. **Merge pull requests #3 to #7.** Done on 2026-12-17, one merge commit each.
2. **Description and topics.** Done on 2026-12-17.
3. **The site.** Done on 2026-12-17: GitHub Pages is on and the workflow ran once ([site.md](site.md)).
4. **Website.** The README links to the site. To do: put the address in the About box.
5. **Social preview.** To do: upload the image by hand in the settings page.
6. **Tidy.** To do: untick « Releases » and « Packages » in the About box while there are none, and turn off the unused Wiki and Projects tabs.

## A line for VISION.md (for the owner)

[VISION.md](../VISION.md) describes the notebook and the agents and does not mention Pocket Habit. It changes only when the owner says so. A possible addition under « Why it exists »:

> Since December 2026 the device also keeps the day: a morning check-in, habits logged in one tap and their trends, in the same plain files (Pocket Habit).

## Direction B, kept

The second direction shown to the owner, « plain ink »: no companion, the name in lower case beside a block of the panel's grey, the sentence *Your day. Your notes. Your AI, when you say so.*, and a drier voice (« Small device. Plain files. Your rules. »). Its images come from the same templates: `BRAND_VARIANT=b tools/brand/build.sh <folder>`.

The two can be mixed: the companion of A with the sentence of B, for example.

## Why these choices

- **A page is read in seconds.** Guides for open-source projects agree on a clear name and one line, then an image, then a way to try it. Studies of README files find that popular projects organise them with lists and images, and that files following GitHub's recommended sections get more stars. These are correlations, not proof.
- **The identity should be true to the object.** A one-bit look and the device's own companion cost nothing to keep consistent, because the firmware draws them.
- **Fun must not oversell.** The product is pre-alpha with one user, so every playful line sits next to a plain statement of where things stand.

Sources: [Venigalla and Chimalakonda, a study of 1,950 README files](https://arxiv.org/abs/2206.10772v1) · [Liu, Noei and Lyons, README files and popularity](https://enoei.github.io/papers/liu2022readme.pdf) · [GitHub Docs, topics](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/classifying-your-repository-with-topics) · [GitHub Docs, social preview](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/customizing-your-repositorys-social-media-preview).
