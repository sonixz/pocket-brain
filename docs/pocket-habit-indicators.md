# Pocket Habit · what to record (Loop 010)

> A proposal from the agent, 2026-12-16, for the owner to confirm (D-031).
> Nothing here is medical advice, and nothing here is on the device yet.

The owner asked: « Qu'est-ce qu'on veut traquer ? C'est quoi nos indicateurs ? » and then « fais des recherches sur le bien-être humain, sans tomber dans la complexité, mais quel indicateur on aurait besoin de consigner ? »

This page answers with a small set. It takes about a minute in the morning, a few taps during the day and half a minute in the evening. Every question can be skipped.

You can try the whole set in the [simulator](../tools/pbmock/README.md). The screens are described in [pocket-habit-ui.md](pocket-habit-ui.md).

## How the set was chosen

Four filters, in this order:

1. **The owner's own notes.** They ask for a morning check-in and an evening check-out, three families (how I feel, habits to encourage, habits to watch), zero told apart from "not recorded", and a small selection of fields, not an exhaustive questionnaire.
2. **What short, widely used questionnaires ask.** If two independent questionnaires ask the same thing in one line, it is worth one tap a day.
3. **What public health guidance gives a number for.** A weekly total means more next to a reference point.
4. **What the owner asked for by name:** satisfying deep work, and sessions to unwind.

An indicator stays only if:

- it can be answered in two seconds, without measuring anything;
- it changes from day to day;
- the owner can act on it.

## What the research says, in short

| Source | What it measures or recommends | What we take from it |
|---|---|---|
| WHO-5 Well-Being Index (WHO, 2024 edition) [1] | Five statements about the last two weeks, each rated 0 to 5: cheerful and in good spirits; calm and relaxed; active and vigorous; woke up feeling fresh and rested; daily life filled with things that interest me. | Mood, calm, energy, sleep, and one question about the day. |
| Single-item wellness measures in team sport (Duignan et al., systematic review, 2020) [2] | In 21 studies, the items used most were muscle soreness (20 studies), fatigue (20), sleep quality (19), stress (14) and mood (6), on 5-, 7- or 10-point scales. | The daily format: the same few things, one line each. The body gauge comes from here. |
| Sleep duration consensus (AASM and SRS, 2015) [3] | Adults should sleep 7 or more hours a night on a regular basis. Healthy sleep also needs good quality, appropriate timing and regularity. | Hours slept, next to sleep quality. |
| WHO guidelines on physical activity (2020) [4] | 150 to 300 minutes of moderate activity a week, or 75 to 150 minutes of vigorous activity; muscle strengthening on 2 or more days a week. | Exercise in minutes, read as a weekly total. |
| Canada's Guidance on Alcohol and Health (CCSA, 2023) [5] | A continuum of risk: 2 standard drinks or fewer a week, low; 3 to 6, moderate; 7 or more, increasingly high. No more than 2 drinks on one occasion. | Alcohol as a count of drinks, read as a weekly total. |
| Micro-breaks meta-analysis (Albulescu et al., 2022) [6] | Breaks of 10 minutes or less give small gains in vigour (d = 0.36) and less fatigue (d = 0.35). There is no reliable gain in performance overall, and longer breaks help performance more. | "Unwind" sessions of 10 or 15 minutes between two blocks of work. |
| The progress principle (Amabile and Kramer, diary study) [7] | 238 employees in 7 companies wrote about 12,000 daily diaries. On their best days, the most prominent event was making progress in meaningful work. | One question after a deep work session: are you satisfied, did you move forward? |
| Advisory on social connection (US Surgeon General, 2023) [8] | Lacking social connection is linked to a higher risk of early death: 29% for social isolation and 26% for loneliness, as reported. | One yes-or-no question in the evening. |
| Time in nature (White et al., 2019) [9] | About 20,000 people in England: 120 minutes or more a week in nature goes with better self-reported health and well-being. It is an association, not a proof of cause. | One yes-or-no tile: time outside today. |

## The proposed set

### Morning routine: how I feel

About a minute. One question per screen.

| # | Indicator | Question | Answer | Why |
|---|---|---|---|---|
| 1 | Hours slept | How many hours did you sleep? | <6, 6, 7, 8, 9+ | [3] |
| 2 | Sleep | How well did you sleep? | 1 to 10 | [1] "fresh and rested", [2] sleep quality |
| 3 | Energy | How is your energy this morning? | 1 to 10 | [1] "active and vigorous", [2] fatigue |
| 4 | Mood | How is your mood? | 1 to 10 | [1] "cheerful and in good spirits", [2] mood |
| 5 | Body | How does your body feel? | 1 to 10. At 4 or less, an optional "where?" | [2] muscle soreness; the owner's note on physical comfort |
| 6 | Calm | How calm do you feel? | 1 to 10 | [1] "calm and relaxed", [2] stress |
| 7 | Alcohol last night | Did you drink alcohol last night? | No, 1, 2, 3, 4+ | [5]. Asked only when yesterday has no entry: the owner's example |
| 8 | Priority | What is your priority today? | One of the habits, or none | It sets the day. It is not a measure |

Questions 2 to 6 are the **five gauges**. They feed the readiness score.

### During the day: what I did

One tap on a tile. Sessions use a timer.

| Indicator | How it is logged | What is kept | Why |
|---|---|---|---|
| Deep work | Start and stop a session, or add minutes already done. Then: "Are you satisfied with this session?" | Minutes, sessions, satisfying sessions | The owner's request; [7] |
| Unwind | A session with a 10 or 15 minute target, or open-ended | Minutes | The owner's request; [6] |
| Exercise | A session, or minutes already done | Minutes | [4] |
| Reading | Nothing to do: the reader already knows the reading time | Minutes | An idea. It needs a hook in the reader's firmware, not checked yet |
| Outside | One tap | Yes or no | [9] |
| Alcohol | +1 for each drink | Count | [5]. A habit to watch: it stays off the sleep screen |

### Evening routine: closing the day

Half a minute.

| Indicator | Question | Answer | Why |
|---|---|---|---|
| Day | How satisfied are you with your day? | 1 to 10 | The owner's note asks for an evening question on general well-being. It is the closest daily form of [1] "things that interest me" |
| Connection | Did you have a real moment with someone today? | Yes or no | [8] |
| Each habit with no entry today | For example "Did you move today?" | Minutes, yes or no, or a count | "No" saves a zero, so a zero day and a forgotten day stay different |

A habit already logged during the day is not asked again.

### Computed, never asked

- **Readiness (0 to 100):** the mean of the answered gauges, shown with at least 3 answers. The rule of D-029 is unchanged. Habits are not part of it, as the owner's note asks.
- **Weekly totals** next to their reference point: exercise, alcohol, hours slept. The reference is context. It is never a goal, a score or a streak.
- **Share of satisfying deep work sessions.**
- **Comparison with the owner's own 30-day average.**
- **Links between indicators,** for example hours slept and next-day energy. The device does not compute them. An agent with the `habits` permission can, through `pb_habit_summary`.

## What changes compared with RC4

RC4 asks five gauges (D-029). The proposal keeps five.

| RC4 gauge | Proposed gauge | Change |
|---|---|---|
| Energy | Energy | None |
| Sleep and recovery | Sleep | Wording only |
| Mood | Mood | None |
| Physical comfort | Body | Wording only |
| Motivation | Calm | **Replaced** |

Why replace motivation:

- Stress, or its opposite calm, is asked by both questionnaire families above. Motivation is asked by neither.
- Drive is caught in a more concrete way by two new questions: the priority of the day, and the satisfaction after a deep work session.

The owner's own note lists motivation, so this is his decision. The alternative is a sixth gauge. It costs one more question each morning and a sixth bar on a card drawn for five.

New indicators: hours slept, day rating, connection, outside, unwind. Deep work replaces "personal projects" and gains the satisfaction question.

## Left out on purpose

- **Food, water, weight, steps, heart rate.** They need counting, measuring or a sensor. The reader has none.
- **Caffeine, screen time, medication and other personal habits.** Any of them can be one of the eight configurable habits. The owner picks his own; the public examples stay generic.
- **The WHO-5 itself.** It covers two weeks, and its score is also used to decide on a further assessment for a mental health condition [1]. Pocket Habit is a journal. It does not screen and does not diagnose.
- **Sleep regularity** (bed and wake times). The sleep consensus names it [3], but it needs two more entries a day. Open.
- **Goals, streaks and points.** The owner's note refuses them.

## Limits

- **This is a journal, not an instrument.** The daily questions borrow their topics from validated questionnaires, but one line a day on a 1 to 10 scale is not validated in this form.
- **Reference points are population guidance.** They are not personal targets and they are not medical advice.
- **Two sources were not read at the source.** The advisory [8] and the nature study [9] refused automated reading in this session. Their figures are quoted as secondary sources report them.
- **The progress principle [7]** was read from an article about the study, not from the study.
- **The nature study [9]** observes one week in one country. Its lead author calls the result an association.
- **The micro-break analysis [6]** rests on 22 samples.
- **The simulator's data is invented.** No pattern it shows is a finding.

## Sources

1. World Health Organization. *The World Health Organization-Five Well-Being Index (WHO-5)*. 2024. <https://www.who.int/publications/m/item/WHO-UCN-MSD-MHE-2024.01>
2. Duignan C, et al. *Single-Item Self-Report Measures of Team-Sport Athlete Wellbeing and Their Relationship With Training Load: A Systematic Review*. Journal of Athletic Training, 2020. <https://pmc.ncbi.nlm.nih.gov/articles/PMC7534939>
3. Watson NF, et al. *Recommended Amount of Sleep for a Healthy Adult: A Joint Consensus Statement of the American Academy of Sleep Medicine and Sleep Research Society*. Sleep, 2015. <https://pmc.ncbi.nlm.nih.gov/articles/PMC4434546/>
4. World Health Organization. *WHO guidelines on physical activity and sedentary behaviour*. 2020. <https://www.who.int/publications/i/item/9789240015128>. The figures are quoted from Bull FC, et al., British Journal of Sports Medicine, 2020: <https://pmc.ncbi.nlm.nih.gov/articles/PMC7719906/>
5. Canadian Centre on Substance Use and Addiction. *Canada's Guidance on Alcohol and Health*. 2023. <https://www.ccsa.ca/canadas-guidance-alcohol-and-health>
6. Albulescu P, et al. *"Give me a break!" A systematic review and meta-analysis on the efficacy of micro-breaks for increasing well-being and performance*. PLOS ONE, 2022. <https://pmc.ncbi.nlm.nih.gov/articles/PMC9432722/>
7. Amabile TM, Kramer SJ. *The Power of Small Wins*. Harvard Business Review, May 2011. <https://hbr.org/2011/05/the-power-of-small-wins>. The figures are quoted from Nobel C, *How Small Wins Unleash Creativity*, HBS Working Knowledge, 2011: <https://www.library.hbs.edu/working-knowledge/how-small-wins-unleash-creativity>
8. Office of the US Surgeon General. *Our Epidemic of Loneliness and Isolation*. 2023. <https://www.hhs.gov/sites/default/files/surgeon-general-social-connection-advisory.pdf>. Not read at the source. The figures are quoted from PBS NewsHour: <https://www.pbs.org/newshour/health/loneliness-poses-health-risks-as-deadly-as-smoking-u-s-surgeon-general-says>
9. White MP, et al. *Spending at least 120 minutes a week in nature is associated with good health and wellbeing*. Scientific Reports, 2019. <https://www.nature.com/articles/s41598-019-44097-3>. Not read at the source. The figures are quoted from the publisher's news release: <https://www.eurekalert.org/news-releases/565027>
