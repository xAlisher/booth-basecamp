# booth-basecamp

> This is a personal, experimental hobby project. It is not an official Logos product. Not audited.


**Booth** — the sovereign, decentralized **broadcaster** for [Logos Basecamp](https://github.com/logos-co/logos-app).
Pick a folder of audio files (or point OBS at Booth), hit **Start**, and it announces your station **over LogosMessaging by topic** — no
central index, no account, no directory server. Each station has a **verifiable, key-based identity**:
broadcasters sign their announces, so a station **is its public key**, not a name anyone can grab.
**Listening lives entirely in the sibling [Receiver](https://github.com/xAlisher/receiver-basecamp)
module** — Booth is broadcast-only.

> **Naming:** the product/repo is **Booth** (`booth-basecamp`) and the UI panel reads **Booth —
> "Decentralized broadcast."** The internal **module IDs stay `radio_module` (core) + `radio_ui`
> (ui_qml)** and the universal API is still **`modules().radio_module`** — unchanged for
> compatibility. Booth is the product name; `radio_*` are the module identifiers.

> **📦 Install:** grab the signed **[release](https://github.com/xAlisher/booth-basecamp/releases)**
> (`radio_module` + `radio_ui`, ✓ Signed by xAlisher) — see [Install](#install-into-logos-basecamp).
> Universal API (`modules().radio_module`) + design-system UI. Runs on Basecamp **v0.2+**: Start →
> MediaMTX → credentials → signed announce published.
> **v0.3.7** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.7)): Booth no longer says **No RLN** while a
> Messaging membership is in its grace period (sending still works then), and shows **Getting membership…** while the
> node is getting one.
> **v0.3.6** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.6)): Basecamp shows the app as **Booth** in its tabs and sidebar (was `radio_ui`).
> **v0.3.5**: **your own station in
> Receiver, and RLN help from one place.** `radio_module` 0.2.3 answers `getLocalAnnounce`, so a Receiver in the same
> Basecamp lists your station as "This Basecamp" (a node never receives its own messages, receiver#118). `radio_ui`
> 0.3.5 shows a red **No RLN** chip when this Basecamp has no Messaging membership; it opens a dialog whose
> **Open RLN Membership** hands off to the [RLN Membership](https://github.com/xAlisher/rln-basecamp) app
> (`basecamp.apps.launch`), which shows why and how to fund it. Basecamp offers to install that app if it's missing.
> The RLN status code Booth used to carry is gone.
> **v0.3.3** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.3)): **Logos Testnet v0.4**
> (delivery_module 0.4.0). `radio_module` 0.2.2 joins the redeployed `logos.test` network through its preset and
> **requires RLN**: every announce carries an RLN proof, with the membership obtained automatically from the network's
> allocator. `radio_ui` 0.3.2 shows why announces are not going out yet (#98).
> **v0.3.2** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.2)): `radio_module` 0.2.1 cleans up
> playlist decoders left behind when Basecamp quit on macOS (#96). `radio_ui` 0.3.1 unchanged.
> **v0.3.1** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.1)): a clearer setup form
> (`radio_ui` 0.3.1, #94): Station → Audio → Advanced (folded, one-line summary) → **Go live**, which says why it
> can't start yet. `radio_module` 0.2.0 unchanged.
> **v0.3.0** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.0)): **macOS (Apple Silicon)
> + a built-in playlist source + zero-install**. `radio_module` 0.2.0 + `radio_ui` 0.3.0, signed, for Linux x86-64
> and macOS. Booth's setup has two tabs: **Playlist** (pick audio files or a folder; gapless, titles as Now playing,
> Quality 64-160 kbps) and **External** (OBS / Liquidsoap / ffmpeg, as before). `mediamtx`, `tor` 0.4.9.16 and
> `ffmpeg` ship inside the package. Also fixes stations being invisible to Receiver 0.5+ (shard layout, #92).
> **v0.2.4** ([release](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.2.4)) made the station
> **visible again on Basecamp 0.3.x** (`radio_module` 0.1.3): delivery_module 0.3.0 moved the `logos.dev`
> preset to Waku cluster 3, so Booth now pins `clusterId: 2` + the logos.test fleet and uses OS-assigned
> ports (a fixed `:60000` could collide at boot). Works on delivery 0.2.x and 0.3.0. RLN stays off for now
> (plan: #78). `radio_ui` 0.2.4 ships a **full-tile 256x256 icon** (manifest 0.6.0).
> **v0.2.2** adds **private streams** — broadcast on a **secret-derived topic** (`hash(Title+Passphrase)`)
> with an **encrypted announce** (`radio_module` 0.1.1 + `radio_ui` 0.2.2). Only listeners with the
> Title+passphrase discover/decode it; relay nodes see a random-hash topic. Public streams unchanged.
> **v0.2.1** adds a **first-launch dependency preflight** (#53) — if `mediamtx`/`tor`/`ffmpeg`/`torsocks`
> are missing, a card shows a checklist + copy-able install command(s) + Re-check (`mediamtx` isn't in apt,
> so Linux gets an `apt` line + a `nix profile install nixpkgs#mediamtx` line).

> Status (2026-07-05): **broadcast-only, universal API + design-system, on the current v0.2 platform.**
> The old **268-only** caveat is resolved (the v0.2 migration fixed the `delivery_module` consumer
> hang, logos-basecamp#150). The Listen tab was removed — listening is the Receiver's job.

---

## Demo

> ⚠️ Screenshots below predate the Booth rebrand + identity work and may be stale — treat them as
> illustrative, not current.

Two machines, no server between them — Booth streams from OBS while a *separate* **Receiver**
discovers the station over LogosMessaging (Waku), verifies its signature, and plays it:

| Booth — start a station | Receiver — discovered, verified & playing |
|:--:|:--:|
| ![Booth: start a station — name, identity, privacy, start](docs/images/demo-host-stream.png) | ![Receiver: the discovered station playing over LogosMessaging](docs/images/demo-listener.png) |

---

## What it does

- **Broadcast a playlist** — pick audio files or a folder; Booth plays them itself, gapless, with the track
  title as *Now playing*. No OBS, no Liquidsoap (`radio_module` 0.2.0, #86).
- **Or broadcast live** — point OBS (or any RTMP/WHIP/SRT source) at a generated ingest URL; Booth runs the
  origin and announces the station.
- **Sign** — every announce is signed with the station's key (see [Station identity](#station-identity-🔑)),
  so listeners can verify who's broadcasting — rename-proof, impersonation-resistant.
- **Choose reach** — announce on the **public** directory topic (everyone's Receiver sees it) or a
  **private** per-stream topic you share out-of-band (invite-only).
- **Choose exposure** — **Hide IP with Tor** (`.onion`, NAT-friendly) or **Show IP (LAN)** for
  local low-latency (see [Privacy](#privacy-🧅)).
- **Sovereign** — no platform, no directory server, no account.

## Quick start (broadcasting)

1. Open **Booth** → name your station → pick a **Station identity** (Anonymous / Autogenerated /
   Keycard) → choose **Public** or **Private** reach → set **Privacy** (Tor / LAN) → **Start**.
2. Booth shows an **OBS setup card** (WHIP / RTMP / SRT). Copy the values into OBS and
   **Start Streaming** in OBS. → **Full guide: [`docs/CONNECTING-OBS.md`](docs/CONNECTING-OBS.md)**
3. When the status light turns **🔴 Live**, your station is signed and announced over LogosMessaging.
   If you picked a signed identity, **share your [station fingerprint](#station-identity-🔑)** so
   listeners can verify it's really you.

Discovery and playback happen in the [Receiver](https://github.com/xAlisher/receiver-basecamp) — Booth
does not listen.

### Broadcast a playlist (no OBS, no Liquidsoap)

1. In **Audio source** pick **Playlist**, then **Add files…** or **Add folder…** (sub-folders included;
   mp3, flac, m4a, ogg, opus, wav…). Choose **Play in order / Shuffle** and **Loop the list / Stop at the end**.
2. **Start.** Booth plays the files into its own origin: one encoder for the whole broadcast, so track
   changes never drop the stream, and the next track is pre-loaded so hand-overs are gapless.
3. While live: **Now playing** shows the track (artist — title from the tags, else the file name), with
   **Pause** (listeners hear silence, the stream stays up), **Next**, an optional now-playing text, and
   edits to the list (**Apply playlist changes**). The playlist survives a restart and auto-resume
   brings the station back playing.

Nothing else to install: `ffmpeg`, `ffprobe`, `mediamtx` and `tor` ship inside the `radio_module` package
(#91, see [Dependencies](#dependencies)). Headless stations can drive the same
thing through the API: `startStream({…, source:"playlist", playlist:{items:[…], shuffle, loop}})`,
`setPlaylist`, `playlistNext`, `playlistPause`, `getPlaylistState`, `setNowPlaying`.

### macOS

Booth builds for **darwin-arm64** (#88) and carries its own helpers, so there is nothing to `brew install`.
If you do set `RADIO_*_BIN` or have tools on `PATH`, Booth finds Homebrew and nix binaries even though macOS
gives apps launched from Finder a minimal `PATH`. macOS has no "kill children with the parent", so Booth records its helper processes and reaps
any left behind by a crash on its next start.

### Public vs. private reach

Announces travel over **LogosMessaging topics**, and as the broadcaster you choose which:

- **Public** — Booth announces on the well-known **directory topic**
  (`/radio-basecamp/1/directory/json`) that every Receiver auto-subscribes to, so your station shows
  up for everyone.
- **Private** — Booth announces on an **unguessable per-stream topic**
  (`/radio-basecamp/1/<random>/json`) that's **not** on the public directory. Share that topic string
  **out-of-band** (e.g. a DM) and only listeners who paste it into their Receiver will see the station
  — an **unlisted / invite-only broadcast**.

Stations drop off a Receiver's list automatically when their heartbeats stop (45 s TTL = 3 missed
heartbeats).

## Station identity 🔑

A station **is its public key, not its name** — so nobody can impersonate you by copying your station
name. Booth signs every announce with **secp256k1 ECDSA**, and the Receiver verifies each one. Pick a
**Station identity** tier from the dropdown:

| Tier | Keys | Portability |
|------|------|-------------|
| **Anonymous** | none — announces are **unsigned** | — |
| **Autogenerated** | a **device-local** key, persisted on this machine | same identity only on *this* device |
| **Keycard** | a **hardware-backed** key derived from a [Logos Keycard](https://github.com/logos-co) | **same identity/fingerprint on ANY device** with the card |

For **Keycard**, hit **Connect Keycard** — the Keycard module holds the key and does the signing; the
private key never leaves the card.

Every **signed** station gets a **3-word, PGP-style fingerprint** derived from its public key — e.g.
**`newborn vocalist uncut`** — shown in the UI as *"Station fingerprint — share so listeners verify
you."* It's the **out-of-band anchor**: tell people your fingerprint, and their Receiver shows the
**same** three words when they tune in. Because the fingerprint is derived from the key (not the name),
renaming your station doesn't change it, and no impostor can reproduce it.

## Privacy 🧅

A **Privacy** toggle picks how your address is exposed:

- **Hide IP with Tor** — Booth runs a **Tor hidden service** in front of its origin and announces a
  `…​.onion` URL. **No IP appears in the announce or on the wire**, and it reaches listeners through
  **NAT with no port-forwarding**. First connect is slower (Tor circuit setup); the Receiver's jitter
  buffer rides out the latency. The `.onion` and stream key **persist across restarts** (rotate on
  demand with ⟳).
- **Show IP (LAN)** — direct pull from the origin for local/low-latency use. The announce carries the
  host address and host↔listener IPs are mutually exposed (LAN-scoped).

Full threat model + ranked options:
[`docs/BRIEF.md` §Privacy](docs/BRIEF.md#️-privacy--threat-model--v1-hides-discovery-not-the-streamers-ip).

## How it works

```
Booth                      LogosMessaging topic          Receiver (sibling module)
 | OBS → MediaMTX (WHIP/RTMP/SRT)   |                         |
 | MediaMTX serves HLS .m3u8        |                         |
 | sign+announce(name,url,pubkey) ->|------------------------>| discovers + verifies signature
 |                                  |   (15s re-announce)     | → shows station fingerprint
 | <====== HTTP: Receiver pulls HLS from MediaMTX (direct or via Tor) ======>|
```

Two modules (tutorial-v3 canonical: core + QML UI):

| Module | Type | Role |
|--------|------|------|
| `radio_module` | `core` | MediaMTX origin control, ingest minting, status polling, secp256k1 signing (device key / Keycard), `delivery_module` announce, heartbeat/TTL |
| `radio_ui` | `ui_qml` (QML-only) | The Booth broadcast panel — identity, privacy, reach, OBS card — calling `radio_module` via the `logos` bridge |

**Key platform facts** (see [`docs/BRIEF.md`](docs/BRIEF.md) §Feasibility): the QML sandbox blocks
network/subprocess, so all I/O (MediaMTX, Tor, signing, delivery) lives in the core module; "Waku" is
now `delivery_module` (LogosMessaging), which has no history query, so discovery is heartbeat-only.

## Dependencies

| Module | Installed name | Repo | Role |
|--------|----------------|------|------|
| **Booth** (this) | `radio_module` | this repo | core logic + signing |
| **Booth UI** (this) | `radio_ui` | this repo | QML UI |
| **delivery** | `delivery_module` | [logos-delivery-module](https://github.com/logos-co/logos-delivery-module) (pinned v0.1.1) | LogosMessaging announce/subscribe |
| **keycard** | `keycard_module` | [logos](https://github.com/logos-co) | hardware-backed signing (Keycard identity tier) |

Runtime helpers are **bundled inside the `radio_module` .lgx** at `<module-dir>/bin/` (#91), built from one
pinned nixpkgs and made relocatable (`@loader_path` on macOS, `$ORIGIN` on Linux):
- **MediaMTX** (ingest / HLS origin), **tor** (Hide IP with Tor; 0.4.9+), **ffmpeg** + **ffprobe** (a trimmed,
  audio-only build for the playlist source). Exact versions: [`radio_module/nix/bundled-versions.txt`](radio_module/nix/bundled-versions.txt).
  We own their security updates: bump the `nixpkgs-helpers` pin, rebuild, re-release.
- **OBS Studio** only if you broadcast live instead of a playlist.

Each binary is resolved as: `RADIO_*_BIN` env override → bundled `<module-dir>[/bin]/<tool>` → `PATH` → known
install dirs (Homebrew, nix profiles, `/usr/local/bin`). The setup card asks `radio_module` (`checkHelpers`)
and stays hidden when everything resolves. Builds need `--impure` until logos-module-builder PR #184 lands:
`cd radio_module && nix build --impure .#lgx-portable`.

## Build

```bash
git add -A                       # Nix only sees tracked files
cd radio_module && nix build     # → result/lib/radio_module_plugin.so
cd ../radio_ui   && nix run .     # launches the UI in logos-standalone-app
```

### Install into Logos Basecamp

**Signed release [v0.3.7](https://github.com/xAlisher/booth-basecamp/releases/tag/v0.3.7)** (✓ Signed by
xAlisher, no `--allow-unsigned`), for **Linux x86-64** and **macOS Apple Silicon**. Nothing else to install:
`mediamtx`, `tor` and `ffmpeg` are bundled in `radio_module`. Needs `delivery_module` 0.4.0 and its RLN modules
(the catalog installs them). Install both artifacts for your platform; `radio_ui` depends on `radio_module`.
For RLN help, also install [RLN Membership](https://github.com/xAlisher/rln-basecamp) (`rln_ui`), or let Booth's
**No RLN** chip offer it.

**GUI (any platform):** Basecamp → Modules → Install LGX Package → `radio_module-0.2.3-<platform>.lgx`, then
`radio_ui-0.3.7-<platform>.lgx` (`<platform>` = `linux-amd64` or `darwin-arm64`).

**Linux CLI:**
```bash
PROF=~/.local/share/Logos/LogosBasecamp
base=https://github.com/xAlisher/booth-basecamp/releases/download/v0.3.7
for a in radio_module-0.2.3 radio_ui-0.3.7; do
  curl -fL -o "$a-linux-amd64.lgx" "$base/$a-linux-amd64.lgx"
  lgpm --modules-dir "$PROF/modules" --ui-plugins-dir "$PROF/plugins" install --file "$a-linux-amd64.lgx"
done
```
Then launch Basecamp and open **Booth**. Headless stations: upgrade with `scripts/upgrade-station.sh` and drop
any `RADIO_DELIVERY_PRESET=logos.dev` export (#92).

From source:

```bash
./scripts/install.sh    # builds both .lgx and lgpm-installs to LogosBasecamp
./scripts/relaunch.sh   # kills logos_host + restarts the AppImage
```

### Installing `delivery_module` (required — it does **NOT** ship with the platform)

> **Update (v0.3.0, 2026-11-12):** on Basecamp 0.3.x the package manager installs `delivery_module` as a
> dependency. radio_module 0.2.0 is verified live against delivery **0.3.3** (Sneg, Miner, macOS). The v0.1.1
> pin below is historical (Basecamp 0.2-era); you only need it on an old host.

`radio_module` depends on `delivery_module`, and **no Basecamp build or catalog bundles it** — you
install it yourself. Pin it to **`v0.1.1`** (rev `0c346c0c`, metadata version `1.1.0`). Do **not** use
`main` or another commit: `radio_module` is compiled against v0.1.1's IPC API, and a newer delivery
drifts the `Q_INVOKABLE` signatures → `"Invalid response"` / load crashes. Pick one path:

**A — prebuilt LGX (no Nix needed).** Grab
[`dist/delivery_module-v0.1.1-linux-amd64.lgx`](dist/delivery_module-v0.1.1-linux-amd64.lgx) (also on
[Releases](https://github.com/xAlisher/booth-basecamp/releases)) and install it:

```bash
MDIR="$HOME/.local/share/Logos/LogosBasecamp/modules"          # Linux profile path
lgpm --modules-dir "$MDIR" --allow-unsigned install --file delivery_module-v0.1.1-linux-amd64.lgx
```

**B — build it from source (Nix).** Same artifact, built locally:

```bash
nix build "github:logos-co/logos-delivery-module/v0.1.1#lgx-portable"
lgpm --modules-dir "$MDIR" --allow-unsigned install --file result/*.lgx
```

**C — no `lgpm`, no Nix (manual dev-install).** Extract the LGX and drop the linux variant in by hand:

```bash
mkdir -p "$MDIR/delivery_module" && tar xzf delivery_module-v0.1.1-linux-amd64.lgx -C /tmp/dm
cp -r /tmp/dm/variants/linux-amd64/. "$MDIR/delivery_module/" && cp /tmp/dm/manifest.json "$MDIR/delivery_module/"
printf linux-amd64 > "$MDIR/delivery_module/variant"
```

`radio_module` + `radio_ui` install the same way (from this repo's Releases — see above).

> **⚠️ Runtime binaries:** the LGX bundles only the plugins (runtime-binary bundling is blocked on
> [logos-module-builder#114](https://github.com/logos-co/logos-module-builder/issues/114)). Install
> `mediamtx` + `ffmpeg` + `tor` via apt/nix, or point the `RADIO_*_BIN` env overrides at them.

## Test (headless)

```bash
# Core — in-process harness (instantiates the plugin; proves start/spawn/mint/status/sign/announce/TTL)
radio_module/tests/run-direct-test.sh
# Core — logoscore load/dispatch smoke
radio_module/tests/run-headless-tests.sh
# Playlist source + child guard — standalone (Qt + ffmpeg; mediamtx on PATH adds the live-origin test)
radio_module/tests/run-playlist-test.sh
# … on the Mac (darwin-arm64): sync + test / build, host from scripts/hosts.local.env (gitignored)
scripts/mac.sh test && scripts/mac.sh build
# UI — QML loads + elements instantiate
cd radio_ui && nix build .#integration-test -L
```

See [`docs/plans/radio-implementation.md`](docs/plans/radio-implementation.md) (evidence matrix)
for exactly what each test proves and what still needs the running AppImage.

## Configuration (env overrides)

| Var | Default | Purpose |
|-----|---------|---------|
| `RADIO_RTMP_PORT` / `RADIO_WHIP_PORT` / `RADIO_SRT_PORT` / `RADIO_HLS_PORT` / `RADIO_API_PORT` | 1935 / 8889 / 8890 / 8888 / 9997 | Origin ports |
| `RADIO_DIRECTORY_TOPIC` | `/radio-basecamp/1/directory/json` | Public discovery topic |
| `RADIO_HEARTBEAT_MS` | 15000 | Re-announce interval |
| `RADIO_TTL_MS` | 45000 | A Receiver drops a station after this without a heartbeat |
| `RADIO_MEDIAMTX_BIN` / `RADIO_FFMPEG_BIN` / `RADIO_FFPROBE_BIN` / `RADIO_TOR_BIN` | found automatically | Binary paths |
| `RADIO_PLAYLIST_KBPS` | 96 | Playlist encoder bitrate (AAC). Listeners pull it over a Tor onion circuit: 160k measured 0.86x real time (stutters), 128k ~1.1x, so 96k leaves headroom |

## License

Free and open source, dual-licensed under either of [MIT](LICENSE-MIT) or
[Apache-2.0](LICENSE-APACHE) at your option — matching the Logos ecosystem convention.
