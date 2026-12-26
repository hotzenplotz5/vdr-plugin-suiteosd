import os, sys, unittest, subprocess
from unittest.mock import mock_open, patch

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
from yavdr_acceptance import Abort, Acceptance, Interrupted, resource_sample, svdrpsend


class FakeVdr:
    """Simulierte Zeit und Player; bildet nur die benutzten Antworten nach."""
    def __init__(self):
        self.now = 0.0
        self.state = self.session = self.events = self.position = 0
        self.length, self.bookmarks, self.path = 40000, {}, ""
        self.reason, self.entry_error, self.replay = 0, 0, 0
        self.fail_start, self.foreign_start = False, False
        self.channel = 1
        self.timers, self.next, self.keys = (550, "No timers defined"), (550, "No active timers"), []

    def sleep(self, s):
        self.now += s
        if self.state == 2:
            self.position += int(s * 1000)
            if self.position >= self.length:
                self.state, self.events, self.reason = 0, self.events + 1, 1
                self.bookmarks.pop(self.path, None)

    def svdrp(self, *a):
        if a[0] == "LSTT":
            return self.timers
        if a[0] == "NEXT":
            return self.next
        if a[0] == "CHAN":
            if len(a) > 1:
                self.channel = self.channel + 1 if a[1] == "+" else int(a[1])
            return 250, f"{self.channel} Test"
        if a[0] == "HITK":
            raise AssertionError("Global HITK must never be used")
        if a[1:3] == ("vaapivideo", "MCTL"):
            self.keys.append(a[3:])
            if int(a[3]) != self.session or not self.state:
                # SVDRP queues successfully; the main-thread session guard refuses execution.
                return 900, "Media command queued"
            action = a[4]
            self.state = {"pause": 3, "resume": 2}.get(action, self.state)
            if action == "seek":
                self.position += int(a[5])
            if action == "stop":
                self.state, self.bookmarks[self.path], self.reason = 0, self.position, 3
            return 900, "Media command queued"
        if a[1:3] == ("vaapivideo", "PLAY"):
            self.path = "/foreign" if self.foreign_start else a[3]
            self.session, self.state, self.events = self.session + 1, 2, self.events + 1
            self.reason = 0
            self.position = self.bookmarks.get(self.path, 0)
            if self.fail_start:
                self.state, self.reason = 0, 5
            return 900, "Playback requested"
        match = len(a) == 4 and a[3] == self.path
        return 250, (f"RESULT=0 STATE={self.state} KIND=1 SESSION={self.session} "
                     f"POSITION_MS={self.position} DURATION_MS={self.length} EVENTS={self.events} "
                     f"UPSTREAM=1 MATCH={int(match)} END_REASON={self.reason} "
                     f"ENTRY_ERROR={self.entry_error} REPLAY={int(bool(self.state or self.replay))}")


def make():
    vdr = FakeVdr()
    return vdr, Acceptance(vdr.svdrp, vdr.sleep, lambda: vdr.now, lambda _: None)


class AcceptanceTest(unittest.TestCase):
    def failed(self, t):
        return [n for s, n in t.results if s == "FAIL"]

    def test_video_flow(self):
        vdr, t = make()
        t.video("/x/video.mkv")
        self.assertEqual(self.failed(t), [])
        self.assertEqual(vdr.bookmarks, {})

    def test_video_only_session_control(self):
        vdr, t = make()
        t.video("/x/video.mkv")
        self.assertEqual(vdr.keys, [("1", "pause"), ("1", "resume"), ("1", "seek", "10000")])

    def test_interrupted_replay_does_not_wait_or_touch_recording(self):
        vdr, t = make()
        t.play("/x/v", "v")
        vdr.state, vdr.reason, vdr.replay = 0, 4, 1
        with self.assertRaises(Interrupted):
            t.wait_own(lambda s: s["STATE"] == 3, 5)
        self.assertEqual(vdr.now, 0)
        vdr.timers = (250, "4 11:9:x")
        with self.assertRaises(Interrupted):
            t.cleanup("/must-not-delete")
        self.assertEqual(vdr.keys, [])
        self.assertEqual(t.results[-1], ("SKIP", "cleanup"))

    def test_interrupted_entry_error_is_failure(self):
        vdr, t = make()
        t.play("/x/v", "v")
        vdr.state, vdr.reason, vdr.entry_error = 0, 4, 1
        with self.assertRaises(Abort) as error:
            t.wait_own(lambda s: False, 5)
        self.assertNotIsInstance(error.exception, Interrupted)

    def test_session_replaced_between_read_and_command(self):
        vdr, t = make()
        t.play("/x/v", "v")
        def race(*args):
            if args[1:3] == ("vaapivideo", "MCTL"):
                vdr.session += 1
            return vdr.svdrp(*args)
        t.svdrp = race
        self.assertTrue(t.control("pause"))  # only the queue was acknowledged
        with self.assertRaises(Abort):
            t.wait_own(lambda state: state["STATE"] == 3, 5)
        self.assertEqual(vdr.state, 2)
        self.assertEqual(vdr.keys, [("1", "pause")])

    def test_missing_control_rejected(self):
        vdr, t = make()
        t.svdrp = lambda *a: (504, "Unknown command")
        with self.assertRaises(Abort):
            t.require_control()
        self.assertEqual(vdr.keys, [])

    def test_bookmark_flow_frees_slot(self):
        vdr, t = make()
        vdr.length = 100000
        t.bookmark("/x/long.mkv")
        self.assertEqual(self.failed(t), [])
        self.assertEqual(vdr.bookmarks, {})

    def test_recording_and_imminent_timer_block(self):
        for timers, nxt in (((250, "1 9:1:x"), (550, "")), ((550, "No timers defined"), (250, "1 120")),
                            ((250, "1 1:1:x"), (250, "1 -30")), ((451, "?"), (550, ""))):
            vdr, t = make()
            vdr.timers, vdr.next = timers, nxt
            with self.assertRaises(Abort):
                t.play("/x/v", "v")
            self.assertEqual(vdr.session, 0)

    def test_no_keys_without_own_session(self):
        vdr, t = make()
        self.assertFalse(t.control("stop"))
        vdr.state, vdr.session, t.session = 2, 5, 4
        t.path = vdr.path = "/x/v"
        t.stop_own()
        self.assertEqual(vdr.keys, [])

    def test_foreign_playback_is_left_alone(self):
        vdr, t = make()
        vdr.state = 2
        with self.assertRaises(Abort):
            t.play("/x/v", "v")


    def test_idle_without_start_is_failure(self):
        vdr, t = make()
        vdr.fail_start = True
        self.assertFalse(t.simple("/x/v", "v", 3))
        self.assertEqual(self.failed(t), ["v"])

    def test_wrong_end_reason_is_failure(self):
        vdr, t = make()
        self.assertIsNotNone(t.play("/x/v", "v"))
        vdr.state, vdr.reason = 0, 5
        self.assertFalse(t.finish("eof", 1))

    def test_wrong_source_never_adopted(self):
        vdr, t = make()
        vdr.foreign_start = True
        with self.assertRaises(Abort):
            t.play("/x/v", "v")
        self.assertEqual(t.session, 0)
        self.assertFalse(t.control("stop"))
        self.assertEqual(vdr.keys, [])

    def test_risk_after_start_blocks_key_and_restore(self):
        vdr, t = make()
        t.play("/x/v", "v")
        vdr.timers = (250, "1 9:1:x")
        with self.assertRaises(Abort):
            t.control("stop")
        t.original_channel, t.last_channel = "1", "2"
        with self.assertRaises(Abort):
            t.restore_channel()
        self.assertEqual(vdr.keys, [])

    def test_native_replay_blocks_start(self):
        vdr, t = make()
        vdr.replay = 1
        with self.assertRaises(Abort):
            t.play("/x/v", "v")

    def test_foreign_channel_preserved(self):
        vdr, t = make()
        t.original_channel, t.last_channel = "1", "2"
        vdr.channel = 3
        with self.assertRaises(Abort):
            t.restore_channel()
        self.assertEqual(vdr.channel, 3)

    def test_legacy_or_incomplete_diagnostic_rejected(self):
        vdr, t = make()
        t.svdrp = lambda *a: (250, "RESULT=0 STATE=0")
        with self.assertRaises(Abort):
            t.status()

    def test_resource_fd_denial_preserves_rss_and_threads(self):
        with patch("yavdr_acceptance.vdr_pid", return_value=123), \
             patch("builtins.open", mock_open(read_data="VmRSS: 1234 kB\nThreads: 8\nFDSize: 64\n")), \
             patch("yavdr_acceptance.os.listdir", side_effect=PermissionError), \
             patch("yavdr_acceptance.subprocess.run") as run:
            self.assertEqual(resource_sample(123), (1234, 8, None))
            run.assert_not_called()

    def test_resource_opt_in_sudo_reads_names_only(self):
        with patch("yavdr_acceptance.vdr_pid", return_value=123), \
             patch("builtins.open", mock_open(read_data="VmRSS: 1234 kB\nThreads: 8\n")), \
             patch("yavdr_acceptance.os.listdir", side_effect=PermissionError), \
             patch("yavdr_acceptance.subprocess.run") as run:
            run.return_value = subprocess.CompletedProcess([], 0, "0\n1\n9\n", "")
            self.assertEqual(resource_sample(123, True), (1234, 8, 3))
            run.assert_called_once_with(["sudo", "-n", "--", "/usr/bin/ls", "-1", "--", "/proc/123/fd"],
                                        capture_output=True, text=True, timeout=5)
            run.return_value = subprocess.CompletedProcess([], 1, "", "denied")
            self.assertEqual(resource_sample(123, True), (1234, 8, None))
            run.return_value = subprocess.CompletedProcess([], 0, "not a descriptor\n", "")
            self.assertEqual(resource_sample(123, True), (1234, 8, None))

    def test_resource_pid_change_rejected(self):
        with patch("yavdr_acceptance.vdr_pid", side_effect=[123, 124]), \
             patch("builtins.open", mock_open(read_data="VmRSS: 1234 kB\nThreads: 8\n")), \
             patch("yavdr_acceptance.os.listdir", return_value=["0"]):
            with self.assertRaises(OSError):
                resource_sample(123)

    def test_resource_cycles_continue_when_fd_unreadable(self):
        _, t = make()
        with patch.object(t, "simple", return_value=True) as play, \
             patch("yavdr_acceptance.resource_sample",
                   side_effect=[(100, 8, None), (100, 8, None), (200, 9, None)]):
            t.resources("/x/short", 123, 3)
        self.assertEqual(play.call_count, 4)
        self.assertIn(("SKIP", "keine-fd-zunahme"), t.results)
        self.assertIn(("PASS", "keine-thread-zunahme"), t.results)
        self.assertIn(("PASS", "speicher-rss"), t.results)

    def test_resource_fd_growth_detected(self):
        _, t = make()
        with patch.object(t, "simple", return_value=True), \
             patch("yavdr_acceptance.resource_sample",
                   side_effect=[(100, 8, 10), (100, 8, 10), (200, 9, 16)]):
            t.resources("/x/short", 123, 3)
        self.assertIn(("FAIL", "keine-fd-zunahme"), t.results)

    def test_journal_failure_not_pass(self):
        _, t = make()
        for result in (subprocess.CompletedProcess([], 1, "", "denied"),
                       subprocess.CompletedProcess([], 0, "-- No entries --", ""),
                       subprocess.CompletedProcess([], 0, "line", "denied")):
            t.journal_result(result)
        self.assertEqual(t.results, [("SKIP", "journal-fehlerzeilen")] * 3)

    def test_svdrp_truncated_response_rejected(self):
        with patch("yavdr_acceptance.subprocess.run",
                   return_value=subprocess.CompletedProcess([], 0, "220 Welcome\n250-partial\n", "")):
            with self.assertRaises(Abort):
                svdrpsend("LSTT")

    def test_unknown_550_is_not_no_timers(self):
        vdr, t = make()
        vdr.timers = (550, "Permission denied")
        with self.assertRaises(Abort):
            t.guard()


if __name__ == "__main__":
    unittest.main()
