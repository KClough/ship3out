# Director Lab

Director Lab lets you replay a suspicious moment at Stock PAL and at 2×, 4× or 8× simulation. Each case tests both rates with the driver's recorded inputs and again with the controls held steady. All four runs start from the same race state.

Use it to answer a specific question, such as **does the second wall hit happen only at 8×?** A large gap between ships tells you where to look, not which result is correct.

## Capture a moment while racing

Launch the Lab executable **without** `--lab` to drive normally. The example enables automatic race recording and recent history at 8×. It does not collect physics traces.

```sh
make lab
build/ship3out-lab --sim-rate 8x --recording auto --rewind on
```

- **J** saves the current moment without pausing. Keep racing. The original recording is not edited.
- **P**, then **U** enters read-only review. Wait for **Review** before pressing **R** to rewind. Use `[` and `]` to step through the recorded past. Press **J** to save the selected input, or **Shift+J** while paused to enter a short note. **Enter** saves; **Esc** cancels.
- **U** returns to the original pause point. **P** resumes driving there. You cannot steer a new path in review. Outside review, ordinary rewind still discards the future and makes the race practice.
- In the results replay or **Play Recording**, use the director to find a moment and save it the same way. The timeline shows up to 32 recent marks; **K** pauses at the next mark and wraps at the end. Review needs Rewind enabled, but saving a mark or watching a recording does not.

Each save creates a separate directory under `events/` in your data directory. Share the whole directory: `race.dmo` is a playable native race and `event.tsv` gives the selected input and optional note. The game build can play the tape; only the Lab build reads the marker. To refine a mark, open the tape in Lab, press **K**, step to the desired point and save a new event:

```sh
build/ship3out-lab --replay PATH/TO/EVENT/race.dmo --replay-settings --no-verify
python3 tools/director_lab.py --out build/cases PATH/TO/EVENT
build/ship3out-lab --view c --lab build/cases
```

## Try a case

Use a desktop checkout with the [build dependencies](BUILDING.md) and game assets configured. `make lab` builds a separate player and matching workers without changing the normal game. Python 3 is needed to generate packs and report reviews, not to play an existing pack. No database service or SQLite dependency is needed.

```sh
make lab
python3 tools/director_lab.py --example --out build/cases
build/ship3out-lab --view c --lab build/cases
```

The example drives a synthetic Porto Kora race. If someone sent you a pack, skip generation and point `--lab` at the directory containing `cases.tsv`. Use a single view: `--view c` for Classic or `--view r` for Remastered. The renderer is independent of the simulation rate.

Run `make check-lab` to test pack generation and verification with real race playback. Only the Lab executable accepts `--lab`, `--lab-trace` and the `--dev FIFO` control channel. Use it for older developer recordings that inject state, such as forced pickups or warps. Ordinary recordings work in both players.

1. Press **E** to pause at the marked event. Press **M** to toggle the measurements. Teal is Stock PAL (A); amber is the comparison (B).
2. Press **B** to switch branches at the nearest recorded simulation time. Compare speed, shield, contact and the paths. The game renders the selected branch live; the panel reads both saved traces.
3. Click **Recorded** or press **I** to switch to **Hold** without changing the rate or time. Does the discrepancy survive when the driver stops correcting? Press **I** again to go back.
4. Press **Home** to return to the fork. Use **H** for half speed and **L** to loop. Pause with **P** and step with `[` and `]`. Look for the *first* difference, not just the biggest one.
5. Press **C**, type a short note and press **Enter**. Then press **1** to confirm, **2** to reject or **3** to flag for another look. **Enter alone does not save the review.** Save or discard the note before switching inputs.

A useful note names a time, branch and observable effect: `+320 ms: B hits the wall again; A clears it. First shield loss looks equal.` Confirm an observed discrepancy, not a theory about its cause.

## Navigate and experiment

Click or tap the panel controls, or use these shortcuts alongside the [recording player controls](README.md#watching-a-race-recording).

| Control | Action |
| --- | --- |
| **F6** | Browse cases. **Tab** cycles sorting by gap, track, category or review. Arrows and Page Up/Down move; **Enter** opens; **Esc** cancels. |
| `,` / `.` | Previous / next case. **F** restricts navigation to flagged cases. |
| **V** | Fold or unfold the panel. |
| **D** | Drive from here in practice. Press again to return to the recorded position, paused. **F7** switches the renderer. |
| **Esc** while editing | Discard the pending note. |
| **0** | Clear the current verdict. Earlier reviews stay in the file. |

Use **Drive** to test whether different steering avoids a hit. Return to the recording before judging the original pair: your practice inputs are not part of that comparison.

## Generate cases from a race

Use a **single native race recording** made at Stock PAL, 2×, 4× or 8× throughout, not a `--record` session, legacy demo or time-trial ghost. For example, run `build/ship3out --sim-rate stock --recording auto --recordings-dir build/races` and finish a race. Substitute its saved filename below.

```sh
python3 tools/director_lab.py --out build/cases --rate 8 --limit 5 race.dmo
```

The scanner looks for new ship contact, shield damage or a drop of at least 5% in horizontal speed. It tries to start about 200 ms before the event. By default it keeps up to three forks, ranked by the larger gap across the two input policies. For Stock PAL recordings, choose the comparison rate with `--rate` (default 8). For faster recordings omit `--rate`: B uses the recorded rate. Use `--game PATH` for a different executable.

To test a specific moment, choose the **1-based input request** (word) at which to fork. This is not a video frame number or a millisecond timestamp. For example, compare the sample race at 4× from word 635:

```sh
python3 tools/director_lab.py --example --out build/cases --fork 635 --rate 4
```

### What the comparison measures

- **Recorded** (default): both branches follow the original recording up to the fork. For an 8× source, B continues the actual 8× run, checked against the original trace. A switches to Stock PAL at the next update and samples the original controls at its own request times. A brief correction between PAL samples can therefore be missed. For a Stock PAL source, A repeats the original run and B holds each PAL sample through its substeps.
- **Hold**: both branches keep the full input at the fork. Later corrections are excluded. The original hit can move or disappear. If the driver never changes input, both policies may look identical.
- The comparison lasts one second or until the source runs out, whichever comes first. The generator skips windows interrupted by settings changes or a pause resume instead of repeating one-shot commands.
- Each policy has its own traces, score and verdict. A saved event pins both markers to your selection and carries your note into the case. For automatic scans the marker identifies the detected event or peak separation. The score is the largest horizontal (XZ) gap in game units. At each PAL result the scanner uses the latest B result no later than that simulation time. The viewer selects the nearest sample when switching.

A small gap can still hide an important shield or contact difference. Conversely, a large gap can result from a slight change in angle well after a similar first impact.

## Verify and share a pack

```sh
build/ship3out-lab --headless --turbo --view c --lab build/cases
python3 tools/director_lab.py --out build/cases --report
```

The first command checks all four runs against their saved state fingerprints. It does **not** compare A against B or verify rendered pixels. If a fingerprint differs, keep the original pack and note the build, case ID, policy, side and word. Recheck with the generating build before interpreting the difference as a physics change.

Share the directory as a unit: `cases.tsv` indexes the forks. Each input policy has an `-a.dmo` / `-b.dmo` pair and matching `.tsv` traces. Include the game revision when sharing. Older packs still open as Hold only. Regenerate from the original race to add Recorded; the old Hold tapes alone cannot recover the driver's corrections. Use a separate directory for a new baseline.

Reviewers can send back just `reviews.tsv`. To import their latest decisions and print the combined report:

```sh
python3 tools/director_lab.py --out build/cases --import-reviews other/reviews.tsv
```

Reviews are append-only. The report lists Hold and Recorded separately. The last entry for each policy ID wins, including a clear. Importing a different verdict or note supersedes the local one in the report; unknown IDs stop the import. Keep separate copies if you want independent opinions.
