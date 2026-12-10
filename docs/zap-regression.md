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

Additional native regression: reverse and forward channel switches with both new frames withheld, then stale ready readback from the immediately preceding generation, then current-generation ready. Check channel readback, preserved scale lifetime and actual OSD flush markers. New CI result pending.

## Remaining real-TV cases

Use the installed reference pair. Do not reinstall, restart, change plugin settings, create/delete timers, modify recordings or force tuner contention. Normal playback and navigation only; use an already scheduled recording when one is active. If no suitable recording exists mark that case NOT_VERIFIED.

| Case | Expected | Evidence |
| --- | --- | --- |
| HD/SD, forward/back and rapid selection | OSD stays open, correct moving picture and audio | User acceptance and 13 successful native switches; audio continuity not separately measured |
| OK and Back | Actual current channel, full-screen geometry restored, Home reopens correctly | Fullscreen scale reset logged; explicit OK/Back and reopen sequence to confirm |
| EPG Yellow / channel browsing / Back | EPG selection never retunes live channel | Native CI PASS; real-TV check pending |
| Existing recording playback, pause/resume, exit | Normal native replay; no late hero switch; live output and geometry restored | Replay marks and owner fixture PASS; actual replay pending |
| Existing active recording | VDR recording priority retained; normal switch or understandable unavailable notice, recording continues | Synthetic unavailable tuner PASS; real contention NOT_VERIFIED |
| ZapCache absent/disabled | Ordinary VDR switch still works | Native fixture PASS; no production setting change requested |
| Rapid reversal with superseded frame | Newest selection only, old image not uncovered | User subjective TV acceptance; new native fixture pending |

Do not infer lip-sync, uninterrupted recording, or complete replay acceptance from a channel-switch log. Directional prefetch optimization and native ZapCache statistics callbacks remain separate; no product behavior changes in this regression slice. No upstream PR or merge is implied.
