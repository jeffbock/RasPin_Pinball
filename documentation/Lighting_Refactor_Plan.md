# Lighting Refactor Plan

## Goal and scope

Unify light control, blinking, animations, and diagnostics for explicitly configured Raspberry Pi GPIO LEDs, TLC59116 LEDs, and up to two NeoPixel chains. GPIO LEDs remain binary; I/O-expander pins cannot be configured as lights, and their existing behavior must not change.

Work on `jbock/lightrefactor`. Preserve unrelated work and existing game behavior, including the gameplay's programmatic NeoPixel effects. This document is a plan; it does not itself implement the refactor.

## Current implementation

- `src/system/Pinball.cpp` drains game output messages, handles LED and NeoPixel sequences separately, and sends staged hardware data. The loop is currently single-threaded, so internal animation and blink updates need not go through the output queue. Windows and Debian have a separate simplified simulator path; both simulator and hardware paths need the shared light flow.
- LED sequences use chip masks, save/restore registers, and defer messages. NeoPixel sequences instead ignore direct messages while active. `LEDDriver` already stages per-PWM and control-register writes and retains failed writes for retry. `NeoPixelDriver` stages pixel data and transmits a complete chain; retain its timing methods, safety limits, instrumentation, and brightness cap.
- `src/user/io_definitions.json` defines output IDs as array indices and identifies each NeoPixel output as a whole chain. `g_NeoPixelSize` currently supplies compile-time chain lengths. `scripts/generate_io_header.py`, `.vscode/tasks.json`, and `CMake/CMakeLists.txt` participate in builds; both build paths must invoke any new generators.
- `src/system/Pinball_Engine.cpp` contains the diagnostics, I/O test, sandbox, and programmatic NeoPixel effects. Preserve reusable and gameplay effects rather than removing them along with sandbox-only tests.

## Design and implementation

### 1. Identity and configuration

- Address each light using a chain identifier and zero-based chain-local ID. Offer a convenience operation whose light argument resolves that ID and chain; adapt existing output-ID helpers for compatibility.
- Represent explicitly configured Pi GPIO LEDs as one chain, TLC LEDs across devices as one logical chain, and each enabled NeoPixel output as its own chain. Keep ordinal IDs separate from physical device and pin mappings.
- Add explicit GPIO-light classification. Leave other GPIO outputs and all I/O-expander behavior unchanged, and reject configurations that designate I/O-expander pins as lights.
- Add user-editable NeoPixel JSON specifying each chain's ordinal pixel IDs, symbolic IDs, and display names. If the optional JSON is absent, use deterministic defaults such as `NP1_0` for every pixel, numbered `0..count-1`. Define supported omissions and consistent handling of partially named chains. Use one authoritative chain-length source for generated metadata, buffers, and runtime lookup.
- Validate all new configuration and animation JSON at build time and at runtime where deployed JSON is read. Check duplicate and out-of-range IDs, invalid identifiers and values, sizes, physical mappings, RGB groups, timings, and references. Fail invalid builds with actionable output; at runtime report contextual errors to the RasPin console without silently substituting defaults or partially applying invalid configurations.
- Log each default actually used as an informational RasPin-console message, identifying the chain, light, and field as applicable. Ensure errors discovered before the console UI is displayed are still reported. A failed build cannot write to a console belonging to an executable that never started, so build-time errors must also appear in build output.
- Generate deterministic C++ definitions and metadata, updating both VS Code debug/release tasks and CMake prebuild dependencies.

### 2. State, color, and hardware updates

- Each light stores six 32-bit ARGB values: main, alternate, current animation, current mode, current hardware, and next. Store main/alternate blink durations and start tick, channel/type, RGB-group membership, and any animation ownership metadata. Each chain stores dirty state, master update interval, and last-send tick.
- Keep logical ARGB values separate from transformed physical output. Treat current hardware as the last successfully applied value, not the last attempted write.
- Scale RGB by alpha once, optimizing alpha `0x00` and `0xFF`. White LEDs use perceptual luminance, approximately `0.299 R + 0.587 G + 0.114 B`; single-color LEDs use their corresponding channel; NeoPixels use all three scaled channels without applying brightness twice. GPIO LEDs use binary output: zero is off and nonzero is on.
- Explicit RGB-member metadata identifies grouped LEDs. The requested ID is the first of three consecutive IDs; their physical pins must be adjacent on the same LED device, and they must contain one red, green, and blue channel in any order. Reject invalid or gapped groups without partially setting them. Non-grouped colored LEDs operate individually.
- With both blink durations nonzero, alternate main and alternate using elapsed monotonic time. A zero main duration selects alternate continuously; a zero alternate duration selects main continuously. When both are zero, bypass blink calculations and use the explicit next value. Mode commands must keep next synchronized so stopping animation restores the latest mode. Use wrap-safe timing.
- Drain external game messages into mode/blink state; advance effects directly in the loop; resolve animation versus mode; stage only actual physical differences; and flush dirty chains only after their master interval. Coalesce pending changes and cancel stale pending writes when the desired value returns to the current output. Preserve independent retries and surface write errors; do not mark failed writes successful. Avoid unnecessary TLC pin writes and redundant full NeoPixel transmissions.

### 3. Sequences, animations, and mode presets

- Generate ordinal C++ sequence/animation structures from JSON ID/ARGB pairs and timings, accepting IDs in any input order. Validate nonempty steps, timing, duplicate or unknown IDs, and identical participant sets across all steps. An ID omitted from the entire animation keeps its live mode/blink value; changing the participant set between steps is an error.
- Preserve one-shot, loop, and ping-pong behavior and programmatic effects. Use common animation metadata, including names, compatibility, and invocation information, for both generated and fixed-function effects.
- While an animation owns a light, game messages update its underlying mode/blink state immediately. On completion or stop, show that latest state. Remove obsolete deferred light messages and register snapshots when their behavior is fully replaced.
- Support a single-step `Sequence` preset for mode initialization. Supply placeholder black/off presets for the existing gameplay modes and one shared pre-game-menu preset, not separate defaults for each pre-game screen. Integrate with actual mode transitions and preserve subsequent game-driven changes.
- Preserve existing light pulse behavior and do not alter I/O pulses. Adapt existing light and sequence helpers and their callers as needed.

### 4. Diagnostics

- Add Light Test to Diagnostics without reducing the menu text size if the layout permits. On entry, stop active test effects and set enabled lights black/off.
- Provide one adjustable item per enabled chain. NeoPixel choices are white, black, red, green, blue, and every compatible registered animation. LED and GPIO choices are all on, all off, and one configured ID on at a time.
- Display chain type, count, lengths, and ordered ID/name lists, or `0..count-1` for unnamed chains. Use scrolling or paging when needed.
- On exit, stop test effects and leave lights black/off. Remove lights from I/O-test navigation, rendering, and activation while preserving tests for true GPIO and I/O-expander pins. Remove sandbox-only lighting controls and tests, retaining reusable and gameplay effects.

### 5. Compatibility and deprecation

Inventory existing callers and retain working adapters for `SendOutputMsg` light operations, `SendRGBMsg`, `SendSeqMsg`, `SendNeoPixelAllMsg`, and `SendNeoPixelSingleMsg`, including old sequence forms as required. Mark chip-specific group blink/dim and brightness APIs for future deprecation rather than removing them:

- `PB_OMSG_LEDCFG_GROUPDIM`, `PB_OMSG_LEDCFG_GROUPBLINK`, and `PB_OMSG_LEDSET_BRIGHTNESS`.
- `LEDDriver::SetGroupMode`, `LEDDriver::GetGroupMode`, `LEDDriver::StageLEDBrightness`, and `LEDGroupMode`.
- `PB_BLINK` and `PB_BRIGHTNESS` where used as light-control APIs.

`StageLEDBrightness` may still be necessary internally for per-pin PWM; deprecate external usage without breaking the driver. Document compatibility limits and ensure legacy group modes do not silently override new per-light control.

## Work order

1. Define and validate light identity, GPIO opt-in, physical mapping, NeoPixel and sequence/preset schemas; implement generators and RasPin-console reporting.
2. Implement the hardware-independent light state/update core and conversion functions. Connect hardware and simulator paths with bounded chain rates, dirty tracking, and reliable write retry.
3. Unify sequences and animation metadata, preserve programmatic effects, and adapt existing APIs.
4. Integrate shared pre-game and gameplay presets, add Light Test, filter I/O Test, and remove sandbox-only light tests.
5. Add isolated, optionally built/removable tests; run targeted checks and available platform builds. Verify Pi hardware separately when available.
6. Audit and update lighting-related documentation, especially `LED_Control_API.md`, `IO_Processing_API.md`, `PBEngine_API.md`, `Platform_Init_API.md`, `NeoPixel_Instrumentation.md`, `NeoPixel_Timing_Methods.md`, `RasPin_Overview.md`, `DoDTable.md`, `Utilities_Guide.md`, `HowToBuild.md`, and `README.md`. Distinguish unrelated 3D lighting references.

## Verification

- Test every new JSON schema: absent versus malformed optional configuration, defaults and chain lengths, out-of-order IDs, duplicate/unknown/out-of-range IDs, invalid names, inconsistent animation participants, and invalid or gapped RGB groups. Verify deterministic generation, actionable build failures, contextual runtime console errors, no partial application, and informational messages for defaults actually used.
- Use a fake clock and fake backends to test alpha endpoints and intermediate values, weighted grayscale, RGB permutations and invalid triplets, binary GPIO, blink zero cases, tick wrap, animation priority and mode updates, loop/stop boundaries, no-op frames, rate-limited coalescing, return-to-current before flush, and failure/retry behavior.
- Test old and new APIs, light pulses, unchanged I/O-expander and non-light GPIO behavior, independently enabled chains, and shared simulator light processing. Keep tests removable or in an optional target.
- Exercise diagnostics with empty, unnamed, and long chains; dynamic animation metadata; entry/exit blackout; ID selection; filtering; and menu layout/navigation. Verify gameplay transitions and the shared pre-game preset.
- Build through the existing Windows VS Code path and available CMake simulator path. On Pi hardware, verify TLC per-pin traffic, NeoPixel full-chain timing and brightness, disabled-driver errors, GPIO polarity, and no writes for unchanged lights. Report unavailable platform or hardware validation explicitly.
