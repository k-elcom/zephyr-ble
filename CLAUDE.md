# CLAUDE.md — zephyr-meetup-ble

Small, self-contained Bluetooth LE samples built on the **Zephyr BLE host/controller API**. They back a "BLE in Zephyr" presentation and double as a set of simple, testable examples. This repo is versioned and meant to be shared; anything presentation-specific lives outside it (see "Workspace layout").

## Goals and constraints

- **Primary target: nRF54L15 DK** (`nrf54l15dk/nrf54l15/cpuapp`). All samples must build and run there.
- **Portable by design.** Use only the generic Zephyr Bluetooth API (`<zephyr/bluetooth/...>`) and devicetree aliases/Kconfig. No Nordic-specific or NCS-specific APIs, no `nrfx` calls in sample code. Board-specific bits go in `app/<name>/boards/<board>.conf|.overlay`, never in `src/`. Porting to another board should mean adding an overlay/conf at most.
- **Works on upstream (vanilla) Zephyr.** This is the default and must always build.
- **Easy to move to NCS.** A separate `west-ncs.yml` manifest is planned (not yet created) so the same sources can be pulled into an nRF Connect SDK workspace. Keep sources free of anything that would break there (no reliance on upstream-only west modules, no hard-coded paths into the Zephyr tree).
- **Keep samples simple.** One concept per sample, minimal code, readable on a slide. Prefer clarity over cleverness or abstraction.

## Zephyr version

Pinned to the **Zephyr 4.4 release line** in [west.yml](west.yml) (`revision: v4.4.2`), not `main`. Do not move it back to `main`; bump to a newer 4.4.x tag deliberately. Check the 4.4 docs/migration guide rather than assuming `main` APIs exist.

[west-4.5.yml](west-4.5.yml) (`revision: v4.5.0`, same module allowlist) exists only to compare the samples with Zephyr 4.5: the `ble_peripheral_blocking_*` samples work on 4.4 and misbehave on 4.5, by design. Every sample must still build on both; 4.4 stays the main pin. The 4.5 build uses a second west topdir next to the 4.4 one (same venv); build the apps of this repo from there by their path in the 4.4 topdir, so edits apply to both.

## Workspace layout

```
my-workspace/             # west topdir — NOT versioned
├── .west/config          # manifest.path = zephyr-meetup-ble, manifest.file = west.yml
├── .venv/                # Python venv
├── zephyr/               # Zephyr checkout (managed by west)
├── modules/              # west modules (cmsis_6, hal_nordic, ...)
└── zephyr-meetup-ble/    # THIS repo (versioned): manifest + samples
```

- Put things worth sharing/versioning (samples, docs, manifests, tests, CI) in `zephyr-meetup-ble/`.
- Put presentation-related notes/drafts/assets in the top-level directory, **outside** this repo. Never commit them here.
- This is a west *manifest repository* (`west.yml` at root), so `west update` run from the topdir fetches Zephyr and modules.

## Repository state

Started from the Zephyr example-application template; the template was adapted in the commit right after "Initial commit" (`repo: Adapt the example-application template`). What remains: `west.yml`, `west-4.5.yml`, `README.md`, `.github/` and `scripts/` (host tools such as `stream.py`); samples go in `app/<name>/`. There is no Zephyr module (`zephyr/module.yml`), no custom board, driver, library or unit-test tree; samples are plain applications.

CI ([.github/workflows/build.yml](.github/workflows/build.yml)) is a Twister **build-only** check, `west twister -T app --integration`, on Ubuntu, once per manifest (`west.yml` = Zephyr 4.4, `west-4.5.yml` = Zephyr 4.5): on push to `main` and on PRs (`.md`-only changes skipped), plus a daily run that is skipped when `main` has no new commits since the last successful daily build. A new sample is covered automatically once it has a `sample.yaml` with `build_only: true` and `nrf54l15dk/nrf54l15/cpuapp` in `integration_platforms` / `platform_allow`; add a scenario with `extra_configs` for each build option listed in README. Run the same check locally from the topdir: `west twister -T zephyr-meetup-ble/app --integration`.

## Build / run

From the west topdir, with the venv active:

```bash
west update                                   # after changing west.yml revisions
west build -b nrf54l15dk/nrf54l15/cpuapp zephyr-meetup-ble/app/<name> -p auto
west flash
```

## Conventions for new samples

- Applications live in the `app/` subdirectory, one directory per application (`app/<name>/`).
- Each application directory has its own `CMakeLists.txt`, `prj.conf`, `README.rst`/`README.md` and `sample.yaml` (so `twister` can build it).
- `prj.conf` enables only what the sample needs (`CONFIG_BT=y`, role-specific options, `CONFIG_BT_DEVICE_NAME`, logging). No board-specific Kconfig in `prj.conf`.
- Use `printk`/`LOG_*` for output visible on the console; avoid extra dependencies.
- Code style: Zephyr (tabs, kernel-style, `SPDX-License-Identifier: Apache-2.0` header). Run `west twister` / `checkpatch` conventions as for upstream Zephyr.
- Commits need DCO sign-off (`git commit -s`) — a `dco.yml` workflow is present.

## Keeping README.md in sync (required)

Every time an application is added, removed or renamed, or a new build configuration option appears (e.g. an `-DEXTRA_CONF_FILE=...` snippet, `-DEXTRA_DTC_OVERLAY_FILE=...`, a sysbuild or board-specific option, a Kconfig the user must pass on the command line), update the "Building and running" section of [README.md](README.md) in the same change. It must list the exact `west build` command for each application and every supported option. Do not finish a task that touches applications or build options without checking the README.

## Notes / gotchas

- `west.yml` uses `name-allowlist` to limit imported modules. When a sample needs another module (e.g. crypto), add it to the allowlist rather than removing the allowlist.
- Git remote: `git@github.com:k-elcom/zephyr-meetup-ble.git`, branch `main`.
