# NL Audio Matrix - VM continuity test harness

## Current signed-driver lab, 17 November 2026

The user explicitly authorized unrestricted experiments inside the existing
TESTNLMATRIX VMware guest. Host drivers/defaults remain untouched. Snapshot
`NL-pre-signed-cable-20261117` is complete. Guest VB-CABLE3.3.1.7 is original,
signed and already installed; TESTSIGNING is No. No test driver is required.

Current source scripts:

- `Collect-GuestAudioState.ps1`, `Prepare-GuestLab.ps1`: guest identity and readiness.
- `Update-GuestSignedCable.ps1`: guarded Inspect/Update/Verify/Rollback; Verify
  reports TARGET_VERIFIED without reinstalling an already correct driver.
- `Test-GuestFocusriteInput.ps1`: input-only ASIO validation, no physical output.
- `Run-StandardWindowsAudioCheck.ps1`: Deploy/Run/Collect, fresh payload hashes
  round-tripped before execution and evidence verified after collection.
- `Test-LegacyWindowsUi.Guest.ps1`: isolated offline checks and real QuickConnect
  only with a run-spec selecting an idle virtual pair; saved state hashes preserved.
- `ChromeAudioCaptureSmoke.Guest.ps1` + `chrome-audio-smoke.html`: installed Chrome,
  fresh temporary profile, exact real virtual input, stereo tones, silent sink.
  No fake device, network call or recording. Hann spectrum checks channel identity;
  final smoke uses1000/2000Hz to separate channel identity from adjacent-tone
  sidebands. Per-window phase residuals are retained and reported as
  PASS_WITH_BROWSER_TRANSIENTS independently of the identity verdict; the native
  checker handles strict full-capture phase continuity separately.
- `Install-ParallelApps.Guest.ps1`: ZIP/manifest verification and two desktop links
  inside a fresh C:\NLMatrixLab\Applications folder; preserves old applications.

Windows PowerShell5.1 compatibility matters: cache child process handles before
WaitForExit, do not Refresh away ExitCode, use Language.NullString for the empty
File.Replace backup path. Asynchronous VMware execution uses native `-noWait`,
not a START command with ambiguous quoting. No `--reload` option is passed.
`NLVM.ps1` is a local credential-bearing helper and remains ignored by Git.

Latest evidence and limitations: `reports/VM_PARALLEL_APPS_2026-11-17.md`.
The signed-route tests report the first second separately. A steady PASS does
not assert a glitch-free startup, a real remote call or stability for hours.

The following sections describe the historical custom-NL-driver harness.

Purpose: repeatable, hash-verified audio continuity/dropout measurement for the
router inside the Windows test VM. One command deploys the router build and
config, records one or more virtual driver capture endpoints while the router
runs, fetches hash-verified WAVs + logs, runs the rigorous analyzer and prints a
PASS/FAIL block. Evidence goes to reports/engine/<Name>/.

Files:

| file | purpose |
|---|---|
| tools/vm/Run-ContinuityTest.ps1 | one-command scenario runner (deploy + run + fetch + analyze + verdict) |
| tools/vm/Run-BaselineMatrix.ps1 | runs the fixed pre-fix scenario matrix and writes HARNESS_BASELINE.md |
| tools/vm/Run-EngineMatrix.ps1 | engine v2 vs legacy-engine A/B matrix on the ABI3 driver (internal or Focusrite scenario sets; writes HARNESS_ENGINE_<profile>.md) |
| tools/vm/Run-QuietWindow.ps1 | waits for <=10% host load, then runs the quiet-window sequence (engine2 balanced/safe/low + legacy control) |
| tools/vm/Run-FinalAcceptance.ps1 | final acceptance suite: continuity, multi-ASIO, late-consumer, end-to-end latency, UI smoke -> FINAL_ACCEPTANCE.md (split verdicts) |
| tools/vm/make_acceptance_report.py | builds the readable FINAL_ACCEPTANCE.md from the per-scenario run dirs (engine/writer vs WAV continuity vs clock/env, startup vs steady counters) |
| tools/vm/Run-ClockIsolation.ps1 + clock_isolation/*.toml + parse_clock_isolation.py | rate-only layer-isolation matrix for the VM audio clock (WASAPI shared/exclusive, MME, DirectSound, virtual endpoints) -> CLOCK_ISOLATION.md |
| tools/vm/Run-SetupLifecycleCheck.ps1 | complete NL installer lifecycle in the VM (suite `setupcheck`): wizard window + screenshot, `--mode diagnose`, `--mode verify /app-selftest`, install/repair/upgrade/idempotent reinstall, uninstall + reboot + RunOnce post-reboot verification, clean reinstall and final verify; writes `setupcheck_summary.json` |
| tools/Diagnose-InstallerHost.ps1 | read-only host preflight for the NL driver install (Secure Boot/TESTSIGNING/HVCI, driver/device/endpoints, space, pending reboot) with verdict and manual steps; never changes the system |
| tools/measure_engine_latency.py | marker-based engine end-to-end latency (router MARKER lines + recorder start_ms) |
| tools/vm/make_baseline_report.py | builds HARNESS_BASELINE.md from run.json files |
| tools/vm/analyzer_selftest.py | self-test of the analyzer with synthetic known defects (10 cases) |
| tools/vm/reanalyze_evidence.py | re-runs the analyzer on existing evidence WAVs and refreshes run.json (no VM), e.g. after an analyzer semantics change |
| tools/vm/recompute_engine_counters.py | per-run kernel counter deltas excluding router-start transient |
| tools/vm/measure_latency.py | end-to-end latency from a recorded click burst + recorder/player start_ms |
| tools/vm/summarize_engine_matrix.py | compact text summary of an engine matrix evidence directory |
| tools/analyze_continuity.py | deterministic continuity analyzer (JSON + human summary) |
| tools/vm/configs/*.json | v3 router configs for the pre-fix baseline scenarios |
| vm/engine/*.json | canonical v3 configs with "engine" block (Lead-provided) |
| vm/baseline/*.exe + *.sha256 | frozen immutable router binaries used by the matrices |

## Quick start (single scenario)

    pwsh -File "K:\AI\NL Audio Matrix\tools\vm\Run-ContinuityTest.ps1" -Name postfix_focus_in_256 -RouterExe "K:\AI\NL Audio Matrix\app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe" -ConfigJson "K:\AI\NL Audio Matrix\tools\vm\configs\focus_in_256.json" -Seconds 20 -CaptureSplitSec 9.5 -InputEndpoint "NL Mic 1" -ExpectSignal

Result block (also in RUN_SUMMARY.txt):

    === CONTINUITY RUN: <Name> ===
    RESULT: PASS|FAIL
    HARNESS: ok=True runner_completed=True wall=41.2s
    ROUTER: asio=... buffer=... callbacks=... framesProcessed=... frames/callback=...
    ROUTER: underruns[d0=0] dropped[d0=0] asioError=False engineHealthy=True
    METERS: age_ms n=... mean=... p50=... p95=... p99=... max=... over20ms=...
    WAV[a0] NL Mic 1: ...\rec_a0.wav
      verdict=PASS preroll=2.1s rms=-17.0dBFS gaps{...} tone{f=...}
    ARTIFACTS: ...\reports\engine\<Name>

Exit codes: 0 PASS, 1 FAIL, 2 harness error.

## How it works

1. Preflight: VM reachable via vmrun, recorder present, stale NLMatrix processes
   killed. A lock file (tools/vm/.vm_busy.lock) prevents concurrent harness runs
   (-Force overrides).
2. Deploy: router exe + config + generated guest runner (PowerShell) copied to
   C:\NLMatrix and verified by SHA256 (certutil on the guest vs Get-FileHash on
   the host). Nothing runs if a hash differs.
3. Run: a generated guest PowerShell script pre-warms the router image with one
   throw-away launch (the first execution of a freshly deployed exe in the test
   VM can be delayed ~9-11 s by Windows AV/loader scanning, which must never
   push the router start past the recorder window), starts one WASAPI recorder
   per requested endpoint (NLMatrixDriverAudioTest.exe --record ...), sleeps the
   lead-in, starts the router (--seconds N), optionally starts a second recorder
   group later, waits for everything with child timeouts, then packs its
   artifacts into one ZIP. Endpoint names with spaces are passed as
   argument-array items, so cmd quoting bugs cannot silently change the device
   (this actually bit an earlier version: the recorder silently opened NL Mic 3
   instead of NL Mic 1). The harness then computes the real recorder/router
   overlap from runner-log timestamps and fails the run below 95% coverage.
4. Fetch: ZIP is copied back and verified against the guest SHA256, expanded,
   WAVs/logs materialized. On timeout/failure a per-file fallback fetch runs.
5. Analyze: tools/analyze_continuity.py per WAV (pre-roll detection, silent
   dropouts, held samples, phase/clock analysis, tone frequency, splices).
6. Verdict: analyzer PASS plus router health (asioError false, engineHealthy
   true, destination underruns 0, dropped 0) plus runner completion.

Recorder limitation: NLMatrixDriverAudioTest.exe stores at most
sampleRate * 10 s per file. For 20 s scenarios use -CaptureSplitSec so a second
recorder group captures the second half (the second file starts with signal, no
pre-roll). The router METERS counters still cover the whole run.

## Key parameters

| parameter | meaning |
|---|---|
| -Name | scenario name; also guest file prefix and default output dir |
| -RouterExe | router binary to deploy (default the local Release build) |
| -ConfigJson | v3 config JSON on the host (required unless -SkipRouter) |
| -Seconds | router run time (--seconds) |
| -RecordSeconds | recorder time (default lead + Seconds + 2); capped at 10 s stored |
| -InputEndpoint | one or more capture endpoints; one recorder each |
| -CaptureSplitSec | start a second recorder group this many s after router start |
| -Tone / -ToneList | expected tone Hz (single / per endpoint) for the analyzer |
| -ToneLevel | nominal tone amplitude (0.25 for testLevel 0.25) |
| -ExpectSignal / -ExpectSilence | require signal onset / require silence (controls) |
| -SkipRouter | recorder-only control run |
| -OutputWav | extra host copy path for the primary WAV |
| -OutputDir | evidence dir (default reports/engine/<Name>) |
| -Force | ignore the VM busy lock |
| -KeepGuestFiles | do not clean guest scratch files |

## Baseline matrix

Pre-fix (frozen binary, so a later rebuild cannot invalidate the reference):

    pwsh -File tools\vm\Run-BaselineMatrix.ps1

Post-fix A/B:

    pwsh -File tools\vm\Run-BaselineMatrix.ps1 -RouterExe "K:\AI\NL Audio Matrix\app\build\NLMatrixRouter_artefacts\Release\NLMatrixRouter.exe" -OutRoot "K:\AI\NL Audio Matrix\reports\engine\postfix"

Scenarios: a) FlexASIO internal test tone -> NL Mic 1, 20 s; b) Focusrite USB
ASIO input -> NL Mic 1 at buffer 256 and 512, 20 s; c) recorder-alone control
10 s; d) four test tones -> NL Mic 1..4, 15 s; e) Focusrite opened with source
enabled but no route (writer-path control); f) Focusrite master + internal test
tone (writer under Focusrite clock); g) Focusrite master with tone -> Mic 1 and
Focusrite input -> Mic 2 in the same run (separates ASIO-input ring problems
from driver-writer problems). Every run saves full router/recorder logs.

## Engine v2 vs legacy-engine A/B (ABI3 driver)

Only after the ABI3 driver install + reboot has been verified, run the two
profiles back-to-back with the same host/VM state:

    pwsh -File tools\vm\Run-EngineMatrix.ps1 -Profile legacy
    pwsh -File tools\vm\Run-EngineMatrix.ps1 -Profile engine2

Frozen binaries:
  vm/baseline/NLMatrixRouterLegacy_ABI3.exe  SHA256 E0C4553C6CF2B7411A0CBB423D349542FFEA89B9839E186F1049CE1A585A8B6B
  vm/baseline/NLMatrixRouter_engine_v2_FINAL.exe  SHA256 9B4E1D652AA523B348DE629A7F1DE6F0081A4048383F1103EEE96D084388F5FB
  vm/baseline/NLMatrixRouter_pre_fix.exe  SHA256 E05BBCFA6D9E72ED227833DA34D0969C0496BA129736629444DAC6E0BA31C9AE

Scenarios (vm/engine configs): internal_balanced 20 s x2, internal_low 20 s,
internal_advanced 20 s, four_pairs_balanced 15 s (440/550/660/770 Hz to
NL Mic 1..4), internal_balanced soak 60 s. Each run uses a SINGLE recorder that
is active for the whole router run plus 10 s margin (the recorder still caps
WAV storage at 10 s; router METERS cover the full run). Legacy profile uses the
same configs (the legacy engine ignores the "engine" block).

Extra optional run (headroom demonstration): config
tools/vm/configs/engine_internal_safe.json with the engine-v2 binary.

A/B results: reports/engine/ENGINE_AB_REPORT.md; raw evidence in
reports/engine/legacy/, reports/engine/engine2/, reports/engine/engine2_safe/;
aggregated tables in HARNESS_ENGINE_legacy.md / HARNESS_ENGINE_engine2.md.

Engine-v2 PASS criteria enforced by the harness in addition to the WAV
analyzer checks: engineState == running (and never restarting/error),
engineHealthy true, asioError false, destination underruns == 0,
writerStarved == 0, driverDroppedBytes == 0, driverUnderrunBytes == 0,
frameDeficit < 0.5% of expectedFrames (otherwise FAIL recorded as
upstream_asio_frame_deficit_pct), capture shortfall <= 10 ms per channel
(analyzer --max-frame-shortfall 480). Legacy METERS lack these fields, so the
legacy row is judged with the base criteria and the new fields are n/a.
Host CPU load is sampled at the start and end of every run and stored in
run.json ("environment") and in the report tables.

## Advanced harness modes

Late-consumer test (recorder starts AFTER the router):

    pwsh -File tools\vm\Run-ContinuityTest.ps1 -Name late_consumer -RouterExe <exe> -ConfigJson vm\engine\late_consumer.json -Seconds 15 -InputEndpoint "NL Mic 1" -Tone 1000 -ToneLevel 0.25 -MaxFrameShortfallFrames 480 -RecorderStartDelaySec 6 -RecordSeconds 27 -ExpectLateConsumer

With -RecorderStartDelaySec the runner starts the router first and the recorder
after the delay; the overlap assertion judges the remaining router window, and
-ExpectLateConsumer requires the destination METERS to report
driverConsumerActive false->true and ringFillMs while no consumer attached to
stay near ringTargetMs (no stale-audio flood).

End-to-end latency (click WAV -> NL Return 2 -> router loop -> NL Mic 1):

    pwsh -File tools\vm\Run-ContinuityTest.ps1 -Name latency -RouterExe <exe> -ConfigJson <latency_loop.json> -Seconds 8 -InputEndpoint "NL Mic 1" -RecordSeconds 14 -LatencyMode -PlayWav <click_3s.wav> -PlayEndpoint "NL Return 2" -PlaySeconds 4

Both NLMatrixDriverAudioTest processes log start_ms; measure_latency.py finds
the recorded burst onset and reports
latency_ms = (rec_start_ms + onset/sr*1000) - play_start_ms, next to the engine
estimatedPipelineMs from METERS.

Multi-ASIO: use vm/engine/multi_asio.json (FlexASIO master + ReaRoute ASIO
extra output + NL Mic 1); check router.log mentions the extra device and METERS
contains the asio-out destination with stable writer counters. NOTE: ReaRoute
ASIO callbacks only tick while a ReaRoute client (REAPER) is running, so the
extra-output starved/writes counters are NOT a valid engine result unless that
client is active; otherwise use the Focusrite as the extra ASIO output.

Clock isolation (VM audio clock attribution, no WAV continuity needed):

    pwsh -File tools\vm\Run-ClockIsolation.ps1

Runs FINAL2 router-only 10 s probes, one FlexASIO.toml at a time (WASAPI
shared/exclusive on HD Audio, shared on the NLMatrix virtual render endpoint and
VB-Cable, DirectSound, MME), records callbacks/s from METERS and writes
reports/engine/clock_isolation/{CLOCK_ISOLATION.md,clock_isolation.json,raw/}.
All variants use the same frozen FINAL2 binary; only the clock source changes.
MEASURED ON THIS VM (2026-10-27): shared/exclusive/DirectSound HD Audio run at
real time but the HD-Audio endpoint clock is ~+2.2% fast vs QPC (virtual
endpoints are accurate); that skew inflates the graph ring and is a
test-environment WARN, not an engine drop. The earlier 2x-period half-rate state
is gone since the 16:36:45 guest boot. The exclusive-mode TOML used as emergency
clock is saved at tools/vm/FlexASIO-exclusive-48000.toml.

## Final acceptance suite

    pwsh -File tools\vm\Run-FinalAcceptance.ps1 -RouterExe <frozen FINAL exe> -ClickWav <click_3s.wav> -LatencyConfig <latency_loop.json> -GuiConfig <gui_profile.json>

Runs: internal_safe x2 + internal_balanced x1; multi-ASIO 15 s; late-consumer
15 s; end-to-end latency; GUI-profile router run + NLMatrixUI --selftest +
last-session profile "engine" object check. Writes
reports/engine/final_acceptance/{final_acceptance.json,FINAL_ACCEPTANCE.md}.
The suite automatically calls tools/vm/make_acceptance_report.py, so the final
table separates **engine/writer**, **WAV end-to-end continuity** and
**clock/environment** verdicts, and shows startup vs steady-state kernel
counter deltas. A clock/env WARN (negative frameDeficit, ring-fill inflation
from the +2.2% HD-Audio virtual clock) does not turn engine or WAV continuity
into a FAIL; both are reported explicitly.

## Environment requirements

* VM running (VMware), guest NLMatrix/nlmatrix, C:\NLMatrix scratch dir.
* Guest: C:\NLMatrix\NLMatrixDriverAudioTest.exe, installed NLMatrix virtual
  audio driver with NL Mic endpoints, FlexASIO + Focusrite USB ASIO.
* Host: vmrun, Python with numpy (default path below).
* No other NLMatrix router/recorder should run in the guest (the harness kills
  them). Do not run two harness instances at once (lock file covers this).
* IMPORTANT for trustworthy numbers: the guest must not have unrelated audio
  activity while measuring (leftover REAPER playback, Windows Update/Defender
  scans). A hidden leftover reaper.exe playing to HD Audio was observed to add
  dropouts to even the FlexASIO control scenario; verify with powercfg /requests
  in the guest before a baseline run.
* Audio stack stays installed; the harness never installs/removes drivers and
  never changes Windows default devices or REAPER/UAD settings.

## Analyzer

    python tools/analyze_continuity.py capture.wav --tone 1000 --tone-level 0.25 --record-window 10 --json out.json

Detects: onset/pre-roll, silent dropout runs (>=2 ms under -80 dBFS), held
(frozen) sample runs, adjacent-sample click statistics, tone frequency (zero
crossings, FFT, exact sine recurrence) and phase continuity (drift ppm, phase
jumps, skipped/duplicated frames), recurrence splice events. Deterministic JSON
(no timestamps, sorted keys, rounded floats) + short human summary. Exit code
0 PASS / 1 FAIL / 2 error.

Analyzer 1.2.0 startup-window classification: every event type (silent gap,
frozen/held run, phase jump, real splice) that starts within
--startup-window-ms (default 50 ms; --startup-grace-ms is a deprecated alias)
of the detected onset is a STARTUP TRANSIENT. Startup events stay visible with
timestamps in the JSON details and are reported as warnings (e.g.
"startup_splice_at_onset=1", "startup_phase_jump_at_onset=1"), but PASS
requires only ZERO STEADY-STATE events of each type. The balanced/safe
differences in the engine reports are therefore startup-only (onset) transients,
not mid-stream defects; the JSON keeps both startup_* and steady_* counters for
gaps, frozen runs, phase jumps and splices.

Splice classification (frozen, analyzer 1.2.0): every recurrence residual event
away from known gaps is classified as
  real splice    - local residual deviation > max(8*sigma_residual, 4e-3) AND
                   adjacent-sample delta > 1.5 * amp * w (outside the expected
                   tone-derivative envelope);
  sub-sample     - any other event (fractional resampler-trim artifact).
PASS requires splices_real == 0; sub-sample events only produce the
subsample_resampler_artifacts warning. The JSON reports events_real /
events_subsample plus per-event class and thresholds. Existing evidence can be
re-analyzed without the VM with tools/vm/reanalyze_evidence.py <root...>.

Caveat on phase-based skipped-frame counts: the count is exact only for jumps
up to half a tone cycle (about 24 samples at 1 kHz / 48 kHz); larger splices are
reported as splice events with a wrap-ambiguous frame count, which is enough to
detect them deterministically.

## Troubleshooting

* "VM busy" -> another harness run is active (or a stale lock: delete
  tools/vm/.vm_busy.lock after checking no test is running, or use -Force).
* "guest not reachable" -> check VMware/VM power state, retry.
* "artifact zip unavailable" -> runner failed/hung; inspect runner.log and
  runner_stdout.log in the evidence dir (per-file fallback still fetches what
  exists).
* Missing WAV: recorder did not start or endpoint name not found; check the
  recorder log in the evidence dir (guest\<name>_a0.log).
* Full router log is kept at <evidence>/router.log for offline parsing.

## Test coordinator (async, compact results)

`tools/Run-TestSuite.ps1` wraps the harnesses above and is the preferred way to run local
tests without polling: it returns immediately, the run continues in its own process, and the
result lands on disk as JSON.

    # smoke: read-only build + guest endpoint/driver identity (seconds)
    .\tools\Run-TestSuite.ps1 -Suite smoke

    # GUI: selftest / real lifecycle (autostart, tray, exit release)
    .\tools\Run-TestSuite.ps1 -Suite guiselftest
    .\tools\Run-TestSuite.ps1 -Suite guilifecycle

    # audio suites (busy-guarded so the user session is never disturbed)
    .\tools\Run-TestSuite.ps1 -Suite quickconnect
    .\tools\Run-TestSuite.ps1 -Suite endpoints -TimeoutMinutes 40

    # read only the compact result, at the next sync point
    Get-Content reports/automation/latest-summary.json

Optional: `-Wait` (interactive), `-ScheduleAt '2026-11-01 03:00'` (one-shot Task Scheduler,
no periodic timer), `-UnregisterTask`, `-KeepRuns N`. Build identity is hash-pinned at start
and re-verified after every step; one run at a time; per-step timeout kills the process tree.
