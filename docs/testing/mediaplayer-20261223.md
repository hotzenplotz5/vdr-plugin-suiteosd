# Native MediaPlayer integration

## Runtime evidence – 2026-12-23

Platform: yaVDR / Ubuntu 26.04.1
VDR: 2.8.4
SuiteOSD: 0.9.70~dev+mpapi4
vaapivideo: 1.12.0, mpapi1 test package

Upstream service:
MediaPlayer-Control-v1.0

## Runtime acceptance

- HOME_OPEN=PASS
- VIDEO_BROWSER_OPEN=PASS
- VIDEO_DIRECTORY_OPEN=PASS
- VIDEO_PLAY=PASS
- SESSION_OWNERSHIP=PASS
- SESSION_RELEASE=PASS
- VIDEO_BROWSER_RETURN=PASS
- VIDEO_RETURN_READBACK=PASS
- VIDEO_RUNTIME_TEST=PASS
- TEST_FIXTURE_CLEANUP=PASS
- TEST_EXIT=0

Fixture: H264/AAC MP4, 1280x720,
25 fps, 15 seconds.

The journal confirmed session acquisition,
session termination, SuiteOSD reopening,
browser restoration and directory readback.

VAAPI decoder ready.
All three relevant services active.

## Model tests

- Video filtering
- Symlink filtering
- Directory sorting
- Directory navigation
- Playback path validation
- Root boundary validation
- External path rejection
- Missing source handling

## Regression tests

- Navigation
- Weather home
- Music home
- Photo gallery
- Photo carousel
- Recording browser
- Detail model

## Release cleanup

Temporary MPPLAY and MPSTOP SVDRP commands
removed. Read-only MPSTATUS retained.

## Remaining verification

- Physical HDMI presentation
- Selection restoration with multiple files
- Runtime acceptance after release cleanup
- Concurrent requests for identical URIs
- Playback termination reason unavailable
  in upstream service v1.0


## Final runtime acceptance – mpapi5

Date: 2026-12-23
SuiteOSD: 0.9.70~dev+mpapi5

Temporary SVDRP control commands:
- MPPLAY_REMOVAL=PASS
- MPSTOP_REMOVAL=PASS
- MPSTATUS=PASS

Three video fixtures with distinct durations:
- A.mp4: 7000 ms
- B.mp4: 15000 ms
- C.mp4: 23000 ms

Runtime results:
- VIDEO_BROWSER_OPEN=PASS
- VIDEO_DIRECTORY_OPEN=PASS
- FIRST_PLAYBACK=PASS
- FIRST_RETURN=PASS
- SECOND_PLAYBACK=PASS
- SELECTION_RESTORED=PASS
- SECOND_RETURN=PASS
- SESSION_RELEASE=PASS
- TEST_FIXTURE_CLEANUP=PASS
- FINAL_RUNTIME_TEST=PASS
- TEST_EXIT=0

Session 1: duration 15000 ms.
Session 2: duration 15000 ms.

The second playback was initiated without further
selection navigation, confirming restoration of B.mp4.

VAAPI decoder ready.
All relevant services active.

Physical HDMI presentation remains independently
unverified.
