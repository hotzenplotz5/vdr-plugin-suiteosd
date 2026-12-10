# ZAP.5 – regression evidence and real-TV checklist

## Frozen reference (2026-12-10)

- SuiteOSD 0.9.50-dev: product 8da36443d1999feb6b98afa1394a4118cf0e870b; tested package 8721db0253d4a5f1e7dc8e3fec3c79259a6bedcd.
- VAAPIVideo 1.10.1 + zapcache2: 79e24f58c0e3ca455789f9b57adbeb93f96810d5.
- ZapCache 0.4.0: d0cc5c49cb0e8da105b639601e062788ca3f54c7.
- yaVDR Resolute, VDR 2.8.4 / ABI 14, Intel i915/iHD, two DVB-C tuners.
- Joint installation PASS, group and library verification PASS; rollback retained on the test host. No product rebuild/install required for the regression-only changes.
- User reports perfect TV behavior. Follow-up journal shows 13 native hero switches (10,11,10,11,12,13,14,15,16,17,18,19,20), including SD and HD, 9 buffered (69.2%), 5 synchronous buffered audio, mean splice delay 835 ms. One missing I-frame (channel 20). One preview ScaleVideo rebuild and one return-to-fullscreen rebuild; no crash in the supplied excerpt. No optical latency measurement. The earlier 4/11 buffered run used different channels and dwell times; these are not matched performance samples.

## Existing automated evidence

[SuiteOSD CI 48627357047](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48627357047), exact package source 8721db0, 14/14 jobs successful. Job 149441608193 actual logs: SUITEOSD_PACKAGE=PASS api=14, SUITEOSD_PACKAGE_LOAD=PASS api=14, NATIVE_HERO_FRAME_GATE PASS, NATIVE_ZAPCACHE PASS, NATIVE_REPLAY_MARKS PASS, NATIVE_HOME_REMOTE PASS. Native VDR with synthetic tuner/output and optional services; not a broadcast or HDMI test. VAAPIVideo [CI 48627153027](https://github.com/hotzenplotz5/vdr-plugin-vaapivideo/actions/runs/48627153027) strict builds 2.8.3/2.8.4 and existing splice contract passed.

Additional native regression: reverse and forward channel switches with both new frames withheld, then stale ready readback from the immediately preceding generation, then current-generation ready. Check channel readback, preserved scale lifetime and actual OSD flush markers. CI 48633602267 at faae263e67f8110aa752266c8a6d1b832ca154aa: 14/14 jobs successful; VDR 2.8.4 job 149463827855 explicitly logged NATIVE_HERO_SUPERSEDED_FRAME PASS, NATIVE_HERO_FRAME_GATE PASS and NATIVE_ZAPCACHE PASS.

## Remaining real-TV cases

Use the installed reference pair. Do not reinstall, restart, change plugin settings, create/delete timers, modify recordings or force tuner contention. Normal playback and navigation only; use an already scheduled recording when one is active. If no suitable recording exists mark that case NOT_VERIFIED.

| Case | Expected | Evidence |
| --- | --- | --- |
| HD/SD, forward/back and rapid selection | OSD stays open, correct moving picture and audio | User acceptance and 13 successful native switches; audio continuity not separately measured |
| OK and Back | Actual current channel, full-screen geometry restored, Home reopens correctly | Real-host SVDRP OK/fullscreen reset and Home reopen PASS; explicit Back alone not separately measured |
| EPG Yellow / channel browsing / Back | EPG selection never retunes live channel | Native CI PASS; real-host EPG key sequence kept live channel unchanged (21:03) |
| Existing recording playback, pause/resume, exit | Normal native replay; no late hero switch; live output and geometry restored | Native fixture PASS; real-host start/stop and live handoff PASS (21:11); pause NOT_VERIFIED |
| Existing active recording | VDR recording priority retained; normal switch or understandable unavailable notice, recording continues | Synthetic unavailable tuner PASS; real contention NOT_VERIFIED |
| ZapCache absent/disabled | Ordinary VDR switch still works | Native fixture PASS; no production setting change requested |
| Rapid reversal with superseded frame | Newest selection only, old image not uncovered | User subjective TV acceptance; new native fixture PASS |

Do not infer lip-sync, uninterrupted recording, or complete replay acceptance from a channel-switch log. Directional prefetch optimization and native ZapCache statistics callbacks remain separate; no product behavior changes in this regression slice. No upstream PR or merge is implied.

## Automated real-host regression, 2026-12-10 21:03

Installed reference unchanged. Operator's SVDRP run returned 17 PASS, 0 FAIL, 1 NOT_VERIFIED (no candidate found by restrictive recording selector), overall PARTIAL. Six successful native switches 20↔21, repeated Home open and OK/fullscreen reset, no live-channel change during EPG key sequence, original channel 20 restored, VDR PID 235132 unchanged, VAAPI decoder ready at 1920x1080/50 Hz. Cumulative ZapCache STAT 19 switches, 9 buffered, 5 synchronous audio, hence no additional buffered hit in this six-switch test. No crash shown. The section labelled "after replay" actually exercised another live-only cycle because replay was skipped; it is not replay evidence. Actual replay, pause/resume and post-replay handoff remain open. No active-recording contention tested. Next: focused normal SVDRP PLAY without forcing a resume reset; verify PLAY readback, PCM state and native return to live. Normal replay can update the recording's resume/history. No product or configuration change.

## Focused real-host replay regression, 2026-12-10 21:11 CET

Operator-supplied evidence, unchanged installed reference pair above. Recording ID 1124, The Doors (H.264, AAC decoded to PCM), VDR PID 235132 before and after. RECORDING_CHECK=PASS, REPLAY_START=PASS, REPLAY_PAUSE=NOT_VERIFIED (ALSA RUNNING), REPLAY_RESUME=PASS (replay and running PCM readback only), REPLAY_STOP=PASS, HERO_AFTER_REPLAY=PASS (20 -> 21), FULLSCREEN_RESTORE=PASS, VDR_STABILITY=PASS. Final CHAN 20, PLAY query 550 Not playing, VAAPI decoder Ready, 1920x1080 at 50 Hz. Normal native replay and return to live are now evidenced; a successful resume readback does not establish that the preceding pause took effect.

Journal: replay 21:11:04; replay H.264 and AAC/PCM confirmed 21:11:05; native replay history baseline HTTP 503 account_revision=0 at 21:11:06; one recovered ALSA underrun at 21:11:17 (300 ms cushion); stop 21:11:23, pmNone then pmAudioVideo 21:11:24; preview ScaleVideo (286,154 478x268) 21:11:26; channel 21 buffered splice (89 frames, 5756 packets, 1680 ms behind live, synchronous audio) and successful native hero switch 21:11:30; channel 20 restored 21:11:33; fullscreen ScaleVideo (0,0 0x0) 21:11:35. Cumulative ZapCache STAT: 21 switches, 10 buffered, 6 synchronous audio, mean buffered delay 920 ms; native picture/playback/correction statistics remain unavailable.

Pause is unresolved, not FAILED: a single ALSA state sample does not establish replay position or video hold. The recovered xrun and history 503 are separate observations, with no established ZapCache causality; do not change AV synchronization or history ownership on this evidence. Active-recording/tuner-contention test still NOT_VERIFIED; use an existing active recording without creating/deleting timers or forcing contention. No restart, reinstall, product code change or upstream publication required for this documentation update.
