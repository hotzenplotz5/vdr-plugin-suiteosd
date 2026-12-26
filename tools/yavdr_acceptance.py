#!/usr/bin/env python3
"""Integrationsabnahme vaapivideo 1.13.0 + SuiteOSD auf yaVDR.

Nur vorhandene Schnittstellen: svdrpsend (CHAN, LSTT, NEXT, PLUG),
PLUG vaapivideo PLAY/STAT/MCTL, PLUG suiteosd MPSTATUS, /proc und journalctl.
Ohne --run wird nur gelesen. Aufnahmen werden nie angefasst.
"""
import argparse, os, re, shutil, signal, subprocess, sys, tempfile, time

MARGIN = 900  # s Abstand zum naechsten Timer
IDLE, OPENING, PLAYING, PAUSED = 0, 1, 2, 3
FINISHED, COMMAND, INTERRUPTED = 1, 3, 4


class Abort(Exception):
    pass


class Interrupted(Abort):
    """Abnahme nicht vollstaendig; keine weiteren Bedienaktionen."""


def svdrpsend(*args):
    result = subprocess.run(["svdrpsend", *args], capture_output=True, text=True, timeout=30)
    lines = [m.groups() for m in (re.fullmatch(r"(\d{3})([- ])(.*)", l) for l in result.stdout.splitlines()) if m]
    body = [(int(c), sep, t) for c, sep, t in lines if c not in ("220", "221")]
    if result.returncode or not body or body[-1][1] != " " or any(c != body[0][0] for c, _, _ in body):
        raise Abort("SVDRP nicht erreichbar: " + " ".join(args))
    return body[0][0], "\n".join(t for _, _, t in body)


def resource_sample(pid, sudo_fds=False):
    """Read only the current VDR process; FD count is optional, not FDSize."""
    if type(pid) is not int or pid <= 0 or vdr_pid() != pid:
        raise OSError("VDR-PID nicht mehr aktuell")
    with open(f"/proc/{pid}/status") as f:
        text = f.read()
    rss = int(re.search(r"^VmRSS:\s+(\d+)", text, re.M).group(1))
    threads = int(re.search(r"^Threads:\s+(\d+)", text, re.M).group(1))
    fd_path = f"/proc/{pid}/fd"
    fds = None
    try:
        fds = len(os.listdir(fd_path))
    except PermissionError:
        if sudo_fds:
            # Never elevate the test runner or read FD targets. No password prompt.
            try:
                result = subprocess.run(["sudo", "-n", "--", "/usr/bin/ls", "-1", "--", fd_path],
                                        capture_output=True, text=True, timeout=5)
                names = result.stdout.splitlines()
                if result.returncode == 0 and all(re.fullmatch(r"[0-9]+", name) for name in names):
                    fds = len(names)
            except (OSError, subprocess.TimeoutExpired):
                pass
    if vdr_pid() != pid:
        raise OSError("VDR-PID waehrend Messung geaendert")
    return rss, threads, fds


class Acceptance:
    def __init__(self, svdrp=svdrpsend, sleep=time.sleep, clock=time.monotonic, out=print):
        self.svdrp, self.sleep, self.clock, self.out = svdrp, sleep, clock, out
        self.results = []
        self.session = 0
        self.path = None
        self.allow_bookmarks = False
        self.original_channel = self.last_channel = None

    def report(self, status, name, detail=""):
        self.results.append((status, name))
        self.out(f"{status:<15} {name} {detail}".rstrip())

    def check(self, name, ok, detail=""):
        self.report("PASS" if ok else "FAIL", name, detail)
        return ok

    # --- Schutz -------------------------------------------------------
    def recording_risk(self):
        code, text = self.svdrp("LSTT")
        if code == 250:
            for line in text.splitlines():
                m = re.match(r"\d+ (\d+):", line)
                if not m:
                    return "Timerliste nicht lesbar"
                if int(m.group(1)) & 8:
                    return "Aufnahme laeuft"
        elif code != 550 or text.strip() != "No timers defined":
            return f"LSTT Code {code}: {text}"
        code, text = self.svdrp("NEXT", "rel")
        if code == 250:
            m = re.match(r"\d+ (-?\d+)", text)
            if not m:
                return "NEXT Antwort nicht lesbar"
            if int(m.group(1)) < MARGIN:
                return "Timer laeuft oder startet in weniger als 15 Minuten"
        elif code != 550 or text.strip() != "No active timers":
            return f"NEXT Code {code}: {text}"
        return None

    def guard(self):
        risk = self.recording_risk()
        if risk:
            if risk in ("Aufnahme laeuft", "Timer laeuft oder startet in weniger als 15 Minuten"):
                raise Interrupted(risk)
            raise Abort(risk)

    # --- Player -------------------------------------------------------
    def status(self):
        args = ("PLUG", "suiteosd", "MPSTATUS")
        code, text = self.svdrp(*args, *([self.path] if self.path else []))
        values = {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", text)}
        required = {"RESULT", "STATE", "KIND", "SESSION", "POSITION_MS", "DURATION_MS",
                    "EVENTS", "UPSTREAM", "MATCH", "END_REASON", "ENTRY_ERROR", "REPLAY"}
        if (code != 250 or values.get("RESULT") != 0 or values.get("UPSTREAM") != 1
                or not required <= values.keys()):
            raise Abort(f"MPSTATUS fehlgeschlagen oder alte Diagnose: {code} {text}")
        return values

    def idle(self):
        state = self.status()
        if state["STATE"] != IDLE or state["REPLAY"]:
            raise Abort("fremde Wiedergabe oder VDR-Replay aktiv")
        return state

    def own(self, state):
        return bool(self.session and state["SESSION"] == self.session and state["MATCH"])

    def own_status(self):
        state = self.status()
        if not self.own(state):
            raise Abort("eigene Sitzung nicht mehr nachweisbar")
        self.check_interrupted(state)
        return state

    def check_interrupted(self, state):
        if self.own(state) and state["STATE"] == IDLE and state["END_REASON"] == INTERRUPTED:
            if state["ENTRY_ERROR"]:
                raise Abort(f"Unterbrochene Sitzung mit Entry-Fehler {state['ENTRY_ERROR']}")
            raise Interrupted(f"MediaPlayer-Sitzung {self.session}: interrupted (4), REPLAY={state['REPLAY']}; Ursache nicht sicher")

    def wait(self, predicate, timeout):
        end = self.clock() + timeout
        while True:
            state = self.status()
            if predicate(state):
                return state
            if self.clock() >= end:
                return None
            self.sleep(0.5)

    def play(self, path, name, kind=None):
        self.guard()
        before = self.idle()
        self.path, self.session = path, 0
        code, text = self.svdrp("PLUG", "vaapivideo", "PLAY", path)
        if code != 900:
            self.report("FAIL", name, f"PLAY {code} {text}")
            return None

        def started(state):
            if state["SESSION"] == before["SESSION"]:
                return False
            if not state["MATCH"] or not state["SESSION"]:
                raise Abort("PLAY-Sitzung gehoert nicht zur Testdatei")
            if self.session and not self.own(state):
                raise Abort("PLAY-Sitzung wurde ersetzt")
            self.session = state["SESSION"]
            self.check_interrupted(state)
            return state["STATE"] != OPENING

        state = self.wait(started, 20)
        if (not state or state["STATE"] not in (PLAYING, PAUSED)
                or state["ENTRY_ERROR"] or (kind is not None and state["KIND"] != kind)
                or (state["STATE"] == PAUSED and kind != 3)):
            self.report("FAIL", name, "kein nachgewiesener Start")
            return None
        self.report("PASS", name + "-start")
        return state

    def control(self, action, *args):
        self.guard()
        state = self.status()
        self.check_interrupted(state)
        if state["STATE"] == IDLE or not self.own(state):
            return False
        # The provider rechecks onlySession on the main thread. A successful
        # queue response is NOT a successful pause/seek/stop.
        return self.svdrp("PLUG", "vaapivideo", "MCTL", str(self.session),
                          action, *map(str, args))[0] == 900

    def wait_own(self, predicate, timeout):
        def match(state):
            if not self.own(state):
                raise Abort("Testwiedergabe wurde ersetzt")
            self.check_interrupted(state)
            return predicate(state)
        return self.wait(match, timeout)

    def finish(self, name, timeout, reason=FINISHED):
        state = self.wait_own(lambda s: s["STATE"] == IDLE and not s["REPLAY"], timeout)
        return self.check(name, bool(state and state["END_REASON"] == reason
                                     and not state["ENTRY_ERROR"]),
                          f"endReason={state['END_REASON']}" if state else "Timeout")

    def stop_own(self):
        if self.session and self.control("stop"):
            return self.finish("stop-eigene-sitzung", 10, COMMAND)
        return False

    # --- Phasen -------------------------------------------------------
    def preflight(self):
        code, text = self.svdrp("PLUG")
        if not self.check("vaapivideo-1.13.0", code == 214 and re.search(r"vaapivideo v1\.13\.0", text) is not None):
            raise Abort("VAAPIVideo 1.13.0 nicht bestaetigt")
        if not self.check("suiteosd-geladen", "suiteosd v" in text):
            raise Abort("SuiteOSD nicht geladen")
        code, text = self.svdrp("PLUG", "vaapivideo", "STAT")
        if not self.check("vaapi-device", code == 900, text.replace("\n", "; ")):
            raise Abort("Ausgabegeraet nicht bereit")
        self.status()
        self.report("PASS", "mediaplayer-api-status")

    def require_control(self):
        code, text = self.svdrp("PLUG", "vaapivideo", "HELP", "MCTL")
        if code != 214 or "MCTL" not in text:
            raise Abort("Sessiongebundenes MCTL fehlt; kein Fallback auf globale Tasten")

    def channel(self):
        code, text = self.svdrp("CHAN")
        match = re.match(r"^(\d+)\s", text)
        if code != 250 or not match:
            raise Abort("aktueller Kanal nicht lesbar")
        return match.group(1)

    def live_tv(self):
        for i in (1, 2):
            self.guard()
            self.idle()
            old = self.channel()
            if self.original_channel is None:
                self.original_channel = self.last_channel = old
            if old != self.last_channel:
                raise Abort("Kanal wurde ausserhalb des QA-Tests gewechselt")
            code, _ = self.svdrp("CHAN", "+")
            if code != 250:
                raise Abort("Kanalwechsel fehlgeschlagen")
            self.last_channel = self.channel()
            self.sleep(4)
            self.check(f"zapping-{i}", old != self.last_channel and
                       self.channel() == self.last_channel and
                       "Decoder: Ready" in self.svdrp("PLUG", "vaapivideo", "STAT")[1],
                       self.last_channel)

    def restore_channel(self):
        if self.original_channel and self.last_channel != self.original_channel:
            self.guard()
            self.idle()
            if self.channel() != self.last_channel:
                raise Abort("fremden Kanalwechsel nicht ueberschreiben")
            code, _ = self.svdrp("CHAN", self.original_channel)
            if code != 250 or self.channel() != self.original_channel:
                raise Abort("Kanal-Wiederherstellung fehlgeschlagen")

    def video(self, path):
        events = self.status()["EVENTS"]
        state = self.play(path, "video", 1)
        if not state or not self.check("video-start", state["STATE"] == PLAYING and state["KIND"] == 1):
            return
        self.check("suiteosd-empfaengt-events", self.status()["EVENTS"] > events)
        if not self.check("pause-command-queued", self.control("pause")):
            return
        paused = self.wait_own(lambda s: s["STATE"] == PAUSED, 5)
        if not self.check("pause", paused is not None):
            return
        self.sleep(2)
        self.check("pause-position-steht", abs(self.own_status()["POSITION_MS"] - paused["POSITION_MS"]) < 1000)
        if not self.check("resume-command-queued", self.control("resume")):
            return
        if not self.check("resume", self.wait_own(lambda s: s["STATE"] == PLAYING, 5) is not None):
            return
        before = self.own_status()["POSITION_MS"]
        if not self.check("seek-command-queued", self.control("seek", 10000)):
            return
        self.check("seek-plus-10s", self.wait_own(lambda s: s["STATE"] == PLAYING and
                                                 s["POSITION_MS"] >= before + 8000, 8) is not None)
        self.finish("natuerliches-ende", 60)

    def simple(self, path, name, seconds, kind=1):
        state = self.play(path, name, kind)
        if state:
            return self.finish(name, seconds + 20)
        return False

    def picture(self, path):
        state = self.play(path, "bild", 3)
        if state:
            self.check("bild-start", state["STATE"] in (PLAYING, PAUSED) and state["KIND"] == 3)
            self.sleep(2)
            self.check("bild-stop", self.stop_own())

    def bookmark(self, path):
        if not self.play(path, "bookmark", 1):
            return
        for _ in range(4):
            if not self.check("bookmark-seek", self.control("seek", 10000)):
                return
            self.sleep(1)
        saved = self.own_status()["POSITION_MS"]
        if not self.check("stop", self.stop_own()):
            return
        if not self.play(path, "wiederaufnahme", 1):
            return
        ok = self.wait_own(lambda s: s["STATE"] == PLAYING and
                           abs(s["POSITION_MS"] - saved) <= 8000, 8)
        self.check("wiederaufnahme-am-bookmark", saved >= 30000 and ok is not None, f"gespeichert={saved}ms")
        # Bis zum Ende: gibt den Bookmark-Platz der Testdatei wieder frei.
        if not self.check("bookmark-ende-seek", self.control("seek", 60000)):
            return
        self.finish("bookmark-testdatei-zu-ende", 90)

    def resources(self, path, pid, cycles, sudo_fds=False):
        def sample():
            return resource_sample(pid, sudo_fds)
        try:
            sample()
        except (OSError, AttributeError) as error:
            self.report("SKIP", "ressourcen", str(error))
            return
        try:
            if not self.simple(path, "aufwaermen", 3):
                return
            self.sleep(3)
            first = sample()
            for i in range(cycles):
                if not self.simple(path, f"wiederholung-{i + 1}", 3):
                    return
            self.sleep(3)
            last = sample()
        except (OSError, AttributeError) as error:
            self.report("SKIP", "ressourcen", str(error))
            return
        rss, threads = (last[i] - first[i] for i in (0, 1))
        if first[2] is None or last[2] is None:
            self.report("SKIP", "keine-fd-zunahme", "FD-Liste nicht lesbar; optional --sudo-fd-count")
        else:
            fds = last[2] - first[2]
            self.check("keine-fd-zunahme", fds <= 5, f"delta={fds}")
        self.check("keine-thread-zunahme", threads <= 2, f"delta={threads}")
        self.report("PASS" if rss <= 81920 else "MANUAL_REQUIRED", "speicher-rss", f"delta={rss} KiB")

    def journal_result(self, journal):
        if journal.returncode or journal.stderr.strip() or not journal.stdout.strip() or "-- No entries --" in journal.stdout:
            self.report("SKIP", "journal-fehlerzeilen", "Journal nicht lesbar oder leer")
            return
        errors = [l for l in journal.stdout.splitlines() if re.search(r"(vaapivideo|suiteosd).*(error|failed)", l, re.I)]
        for line in errors[:10]:
            self.out("  LOG " + line)
        self.report("MANUAL_REQUIRED" if errors else "PASS", "journal-fehlerzeilen", str(len(errors)))

    def cleanup(self, directory):
        try:
            self.guard()
            state = self.status()
            self.check_interrupted(state)
            if state["STATE"] != IDLE and self.own(state):
                if state["KIND"] == 1 and not self.allow_bookmarks:
                    if not self.finish("cleanup-natuerliches-ende", 90):
                        raise Abort("Video nicht beendet; kein Stop ohne Bookmark-Freigabe")
                elif not self.stop_own():
                    raise Abort("Testwiedergabe nicht beendet")
            self.restore_channel()
            self.idle()
        except Interrupted:
            self.report("SKIP", "cleanup", f"Unterbrochen; Testmedien bleiben: {directory}")
            raise
        except (Abort, OSError, subprocess.TimeoutExpired) as error:
            self.report("FAIL", "cleanup", f"{error}; Testmedien bleiben: {directory}")
        else:
            shutil.rmtree(directory)

    def manual(self):
        for name in ("live-bild-nach-zapping", "videobild-und-ton", "flac-und-pcm24-hoerbar",
                     "hdr10-hlg-ausgabe-am-tv", "sdr-fallback", "image-nex-hdr-foto-und-schneller-wechsel",
                     "mp3-dvd-lpcm24", "suiteosd-navigation-und-rueckkehr", "suiteosd-ok-fortsetzen-rot-von-anfang"):
            self.report("MANUAL_REQUIRED", name)
        self.report("SKIP", "firstpicture-legacy-fallback", "live nicht schaltbar; make check-navigation")

    def summary(self):
        counts = {k: sum(s == k for s, _ in self.results) for k in ("PASS", "FAIL", "SKIP", "MANUAL_REQUIRED")}
        self.out("SUMME " + " ".join(f"{k}={v}" for k, v in counts.items()))
        return 1 if counts["FAIL"] else 0


def fixtures(directory, allow_bookmarks=False):
    """Testmedien nur im eigenen Temporaerverzeichnis erzeugen."""
    def make(name, *args):
        path = os.path.join(directory, name)
        ok = subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", *args, "-threads", "2", path], timeout=180).returncode == 0
        if ok:
            os.chmod(path, 0o644)
        return path if ok else None
    tone = lambda s: ["-f", "lavfi", "-i", f"sine=frequency=440:sample_rate=48000:duration={s},volume=0.2"]
    video = lambda s: ["-f", "lavfi", "-i", f"testsrc2=size=1280x720:rate=25:duration={s}"]
    h264 = ["-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-c:a", "aac"]
    hdr = lambda trc: [*video(8), "-c:v", "libx265", "-preset", "ultrafast", "-pix_fmt", "yuv420p10le",
                       "-color_primaries", "bt2020", "-color_trc", trc, "-colorspace", "bt2020nc",
                       "-x265-params", f"log-level=error:pools=2:frame-threads=2:colorprim=bt2020:transfer={trc}:colormatrix=bt2020nc"]
    return {
        "video": make("video.mkv", *video(40), *tone(40), *h264),
        "long": make("long.mkv", *video(120), *tone(120), *h264) if allow_bookmarks else None,
        "short": make("short.mkv", *video(3), *tone(3), *h264),
        "flac24": make("tone.flac", *tone(6), "-c:a", "flac", "-sample_fmt", "s32", "-bits_per_raw_sample", "24"),
        "pcm24": make("tone.wav", *tone(6), "-c:a", "pcm_s24le"),
        "picture": make("picture.png", "-f", "lavfi", "-i", "testsrc2=size=1920x1080", "-frames:v", "1"),
        "hdr10": make("hdr10.mkv", *hdr("smpte2084")),
        "hlg": make("hlg.mkv", *hdr("arib-std-b67")),
    }


def vdr_pid():
    r = subprocess.run(["systemctl", "show", "vdr", "-p", "MainPID", "--value"], capture_output=True, text=True)
    return int(r.stdout.strip() or 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="store_true", help="schaltet Kanaele und spielt Testmedien ab")
    parser.add_argument("--allow-bookmarks", action="store_true",
                        help="Stop/Wiederaufnahme testen; kann den aeltesten der 5 Bookmarks verdraengen")
    parser.add_argument("--check-recordings", action="store_true", help="nur Aufnahmeschutz pruefen")
    parser.add_argument("--cycles", type=int, default=10)
    parser.add_argument("--sudo-fd-count", action="store_true",
                        help="nur FD-Liste bei fehlenden Leserechten per sudo -n lesen (kein Passwortprompt)")
    parser.add_argument("--check-resources", action="store_true", help="nur RSS, Threads und FD-Zahl lesen")
    args = parser.parse_args()
    if args.cycles < 1:
        parser.error("--cycles muss positiv sein")
    test = Acceptance()
    test.allow_bookmarks = args.allow_bookmarks
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    try:
        if args.check_resources:
            rss, threads, fds = resource_sample(vdr_pid(), args.sudo_fd_count)
            print(f"PASS RSS_KIB={rss} THREADS={threads}")
            if fds is None:
                print("SKIP FD_COUNT nicht lesbar")
            else:
                print(f"PASS FD_COUNT={fds}")
            return 0
        if args.check_recordings:
            test.guard()
            print("PASS keine Aufnahme laeuft oder steht an")
            return 0
        test.preflight()
        if not args.run:
            test.report("SKIP", "wiedergabe", "ohne --run")
            test.manual()
            return test.summary()
        test.require_control()
        test.guard()
        test.idle()
        pid, since = vdr_pid(), time.strftime("%Y-%m-%d %H:%M:%S")
        directory = tempfile.mkdtemp(prefix="vdr-mp-qa-")
        os.chmod(directory, 0o755)
        try:
            media = fixtures(directory, args.allow_bookmarks)
            test.live_tv()
            steps = [("video", "video", test.video), ("picture", "bild", test.picture),
                     ("flac24", "flac24-wiedergabe", lambda p: test.simple(p, "flac24-wiedergabe", 6, 2)),
                     ("pcm24", "pcm24-wiedergabe", lambda p: test.simple(p, "pcm24-wiedergabe", 6, 2)),
                     ("hdr10", "hdr10-dekodierung", lambda p: test.simple(p, "hdr10-dekodierung", 8)),
                     ("hlg", "hlg-dekodierung", lambda p: test.simple(p, "hlg-dekodierung", 8))]
            for fixture, name, step in steps:
                if media[fixture]:
                    step(media[fixture])
                else:
                    test.report("SKIP", name, "ffmpeg kann Testmedium nicht erzeugen")
            if args.allow_bookmarks and media["long"]:
                test.bookmark(media["long"])
            else:
                test.report("SKIP", "stop-und-wiederaufnahme", "nur mit --allow-bookmarks")
            if media["short"]:
                test.resources(media["short"], pid, args.cycles, args.sudo_fd_count)
            test.live_tv()
            test.check("vdr-ohne-neustart", pid > 0 and vdr_pid() == pid)
            journal = subprocess.run(["journalctl", "-u", "vdr", "--since", since, "--no-pager", "-o", "cat"],
                                     capture_output=True, text=True)
            test.journal_result(journal)
        except Interrupted:
            test.report("SKIP", "cleanup", f"Unterbrochen; keine Bedienaktion; Testmedien bleiben: {directory}")
            raise
        except BaseException:
            test.cleanup(directory)
            raise
        else:
            test.cleanup(directory)
        test.manual()
        return test.summary()
    except Interrupted as error:
        test.report("SKIP", "abbruch", str(error))
        return test.summary() or 3  # unvollstaendige Abnahme ist niemals Erfolg
    except (Abort, subprocess.TimeoutExpired, OSError, AttributeError) as error:
        test.report("FAIL", "abbruch", str(error))
        test.summary()
        return 2


if __name__ == "__main__":
    sys.exit(main())
