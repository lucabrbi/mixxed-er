<p align="center">
  <img src="https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/res/images/icons/scalable/apps/mixxed-er.svg" width="104" alt="">
</p>

<h1 align="center">Mixxed-er</h1>

<p align="center">
  DJ software for the Mac that looks as good as it sounds.<br>
  Two decks, moving light, nothing in the way.
</p>

<p align="center">
  <a href="https://github.com/lucabrbi/mixxed-er/releases/latest/download/Mixxed-er.dmg"><b>Download for Mac</b></a>
  &nbsp;·&nbsp;
  <a href="#install">One-line install</a>
  &nbsp;·&nbsp;
  <a href="#screenshots">Screenshots</a>
</p>

![Mixxed-er playing two synced tracks: the discs spin, the waveforms scroll and the meters move with the music](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/00-live.webp)

## Why I made this

I didn't like Mixxx's UI, so I just wanted to make my own.

[Mixxx](https://mixxx.org) is a great, free DJ engine. I kept the engine and
gave it a new face: new decks, knobs, faders, waveforms, icons and motion.

## Install

Paste this into Terminal:

```bash
curl -fsSL https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/install.sh | sh
```

It downloads about 42 MB, puts Mixxed-er in Applications and opens it. Run it
again any time to update.

**Prefer clicking?** [Download the DMG](https://github.com/lucabrbi/mixxed-er/releases/latest/download/Mixxed-er.dmg)
and drag Mixxed-er into Applications. The app isn't notarized by Apple, so macOS
blocks it the first time you open it. Go to System Settings → Privacy &
Security, scroll down and click **Open Anyway**.

You need a Mac with Apple silicon (M1 or newer) and macOS 11 or later.

## Screenshots

![The dark theme, Void, with two synced tracks playing](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/01-night-shift.jpg)

![Void and Paper, the two themes, side by side](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/02-void-and-paper.jpg)

![A close look at the spinning disc](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/03-the-disc.jpg)

![Three-colour waveforms with beat grid](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/04-waveforms.jpg)

![The light theme, Paper](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/05-paper.jpg)

![Details: time, tempo, hot cues, mixer, waveforms and library](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/06-details.jpg)

![Effects and samplers open under the decks](https://raw.githubusercontent.com/lucabrbi/mixxed-er/main/docs/screenshots/07-effects-and-samplers.jpg)

<sub>Real renders of the app, some of them cropped, tilted or lit for effect. The tracks, artists and covers are made up.</sub>

## What it does

- **It moves with the music.** Spinning gradient discs, a glowing orb in the
  mixer, and dot patterns that react to what's playing.
- **Two themes.** Void is near-black. Paper is bright cards on black.
- **Waveforms you can read.** Bass, mids and highs each have their own colour,
  with a beat grid and a bar counter.
- **Your own files, sorted for you.** Drop a song into your music folder and it
  shows up by itself, with its tempo and key already worked out.
- **Everything you need to mix.** Sync, 8 hot cues per deck, loops, beat jumps,
  EQ, filters, effects, samplers, headphone cueing and recording.
- **Controllers.** Works with the controller mappings that come with Mixxx, plus
  a rewritten one for the Numark Mixtrack Pro.

## Build it yourself

You need Xcode's command line tools, CMake and Ninja.

```bash
git clone --depth 1 https://github.com/lucabrbi/mixxed-er.git
cd mixxed-er
source tools/macos_buildenv.sh setup   # about 1.5 GB of dependencies
cmake -S . -B build -G Ninja
cmake --build build
```

The look lives in [`res/skins/Mixxed-er`](res/skins/Mixxed-er) and
[`tools/mixxed-er`](tools/mixxed-er). After changing a colour, run
`python3 tools/mixxed-er/build_skin.py`.

## Credits and license

Mixxed-er is a modified version of [Mixxx](https://github.com/mixxxdj/mixxx)
2.6, changed in December 2026. The audio engine, the library and the controller
support are the work of the [Mixxx team](https://mixxx.org) and its many
contributors. This is an independent project, not made or endorsed by them.

Free software under the GNU General Public License, version 2 or later. See
[LICENSE](LICENSE).

Made by [Luca Barbieri](https://github.com/lucabrbi).
