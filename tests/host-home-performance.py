#!/usr/bin/env python3
"""Read-only data-plane diagnostics on a running VDR, with remote OSD keys.

Run only when nobody else is using the TV. No builds, restarts, timer or
recording mutations, cache clearing, screenshots or persistent settings.
Requires SuiteOSD PERF support (0.9.56-dev or newer).
"""
import argparse
import collections
import json
import re
import socket
import statistics
import subprocess
import time

RAILS = ("Live-TV", "EPG now", "EPG next", "Continue", "New recordings",
         "Recommendations", "Movies", "Series", "Film genres", "Folders",
         "Random folder", "Recent", "Music albums", "Music genres",
         "Favorites", "Playlists", "Music history", "Photos")
FIELDS = re.compile(r"(\w+)=([^\s]+)")


def fields(message):
    return dict(FIELDS.findall(message))


def report(entries, run, start):
    rows = collections.defaultdict(list)
    routes = collections.defaultdict(list)
    jobs = {}
    stages = collections.defaultdict(dict)
    for stamp, message in entries:
        f = fields(message)
        if f.get("run") != str(run):
            continue
        if "HOME_RAIL_FRAME " in message:
            rows[(int(f["view"]), int(f["section"]))].append(f)
        elif "HOME_JOB " in message:
            jobs.setdefault(f["id"], []).append(f)
        elif "HOME_HTTP " in message:
            routes[f["route"]].append(f)
        elif "HOME_TRACE " in message:
            stages[f["id"]].setdefault(f["stage"], int(f["ns"]))
    print("RUN", run)
    cache = next((fields(message).get("warm") for _, message in entries
                  if "HOME_PERF warm=" in message), None)
    print("ACTUAL_CACHE", {"0": "cold", "1": "warm"}.get(cache, "NOT_VERIFIED"))
    for (view, section), frames in sorted(rows.items()):
        first = frames[0]
        last = frames[-1]
        valid = next((f for f in frames if int(f["artwork"]) > 0), None)
        complete = next((f for f in frames if int(f["slots"]) > 0
                         and f["slots"] == f["artwork"]
                         and f["state"] == "ready"), None)
        def delta(f):
            return "NOT_VERIFIED" if f is None else "%.3f" % (
                (int(f["ns"]) - int(first["ns"])) / 1e6)
        print("RAIL view=%d section=%d name=%s first_stable_ms=%.3f "
              "first_artwork_after_stable_ms=%s all_slots_after_stable_ms=%s "
              "last_state=%s cards=%s slots=%s artwork=%s" %
              (view, section, RAILS[section], (int(first["ns"])-start)/1e6,
               delta(valid), delta(complete), last["state"], last["cards"],
               last["slots"], last["artwork"]))
    seen = {section for _, section in rows}
    print("RAILS_NOT_OBSERVED", ",".join(str(i) for i in range(len(RAILS))
                                       if i not in seen) or "none")
    for route, requests in sorted(routes.items()):
        durations = [int(f["duration_us"])/1000 for f in requests]
        print("HTTP route=%s n=%d median_ms=%.3f max_ms=%.3f" %
              (route, len(durations), statistics.median(durations), max(durations)))
        for metric in ("core_receive_us", "core_handler_us", "history_lease_us",
                       "history_cache_us", "history_binding_us",
                       "history_project_us", "history_admission_us"):
            values = [int(f[metric])/1000 for f in requests
                      if int(f.get(metric, "-1")) >= 0]
            if values:
                print("  phase", metric, "n=%d median_ms=%.3f max_ms=%.3f" %
                      (len(values), statistics.median(values), max(values)))
        for f in sorted(requests, key=lambda x: int(x["duration_us"]), reverse=True)[:3]:
            print("  request", f, "jobs", jobs.get(f["id"], []))
    for ident, job in sorted(jobs.items(), key=lambda x: int(x[0])):
        times = stages.get(ident, {})
        def elapsed(a, b):
            return "%.3f" % ((times[b]-times[a])/1e6) if a in times and b in times else "NOT_VERIFIED"
        queued = int(job[0].get("queued_ns", "0"))
        worker = times.get("worker_start")
        queue = "%.3f" % ((worker-queued)/1e6) if queued and worker else "NOT_VERIFIED"
        print("JOB", ident, "sections", ",".join(x["section"] for x in job),
              "queue_ms", queue, "worker_ms", elapsed("worker_start", "worker_return"),
              "readback_ms", elapsed("worker_return", "take"),
              "cache_ms", elapsed("poster_cache_lookup_begin", "poster_cache_lookup_end"),
              "decode_first_ms", elapsed("decode_begin", "decode_end"),
              "scale_first_ms", elapsed("poster_scale_begin", "poster_scale_end"))
    for _, message in entries:
        if "HOME_PERF" in message or "SUITEOSD_SLOW_" in message:
            print(message)
    return seen


class Vdr:
    def __init__(self, port):
        self.port = port

    def send(self, command, expected=250):
        with socket.create_connection(("127.0.0.1", self.port), timeout=5) as sock:
            sock.settimeout(10)
            with sock.makefile("rwb") as stream:
                def reply():
                    lines = []
                    while True:
                        raw = stream.readline()
                        if not raw:
                            raise RuntimeError("SVDRP disconnected")
                        lines.append(raw.decode(errors="replace").strip())
                        if raw[3:4] == b" ":
                            return int(raw[:3]), " ".join(lines)
                code, greeting = reply()
                if code != 220:
                    raise RuntimeError(greeting)
                stream.write((command+"\r\n").encode())
                stream.flush()
                code, message = reply()
        if code != expected:
            raise RuntimeError(command + ": " + message)
        return message

    def key(self, key, delay=.35):
        self.send("HITK " + key)
        time.sleep(delay)


def mark():
    return time.time(), time.monotonic_ns()


def journal(start):
    result = subprocess.run(
        ["journalctl", "-b", "-u", "vdr.service", "--no-pager", "-o", "json",
         "--since", "@%d" % (int(start[0])-1)],
        text=True, capture_output=True, check=True)
    entries = []
    for line in result.stdout.splitlines():
        try:
            row = json.loads(line)
            stamp = int(row["__MONOTONIC_TIMESTAMP"])*1000
            message = row["MESSAGE"]
            if stamp >= start[1] and isinstance(message, str) and "suiteosd:" in message:
                entries.append((stamp, message))
        except (ValueError, KeyError, TypeError):
            continue
    return entries


def wait(start, predicate, timeout=15):
    deadline = time.monotonic()+timeout
    while time.monotonic() < deadline:
        for _, message in journal(start):
            if predicate(message):
                return message
        time.sleep(.25)
    raise RuntimeError("Expected journal marker missing")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=6419)
    parser.add_argument("--dwell", type=float, default=6)
    parser.add_argument("--open-wait", type=float, default=10)
    parser.add_argument("--fast-dwell", type=float, default=.30)
    parser.add_argument("--scenario", action="append",
                        choices=("warm", "rapid", "scroll", "scroll-fast", "recordings", "music", "short"),
                        help="run only the selected scenario(s); default: all")
    args = parser.parse_args()
    if args.dwell < 1 or args.open_wait < 1:
        parser.error("waits must be at least one second")
    if args.fast_dwell < .15:
        parser.error("fast navigation dwell must be at least 0.15 seconds")
    selected = set(args.scenario or ("warm", "rapid", "scroll", "scroll-fast", "recordings", "music", "short"))
    vdr = Vdr(args.port)
    status = vdr.send("PLUG suiteosd PERF STATUS")
    if "HOME_TRACE=ON" not in status and "HOME_TRACE=OFF" not in status:
        raise RuntimeError("Unsupported PERF response: " + status)
    restore = "ON" if "HOME_TRACE=ON" in status else "OFF"
    active = False
    recordings_return = "NOT_TESTED"
    music_return = "NOT_TESTED"
    def open_home():
        nonlocal active
        start = mark()
        vdr.send("PLUG suiteosd MAIN")
        active = True
        message = wait(start, lambda m: "HOME_TRACE " in m and
                       fields(m).get("stage") == "first_flush" and
                       int(fields(m).get("run", "0")) > 0)
        return start, int(fields(message)["run"])

    def close_home():
        nonlocal active
        start = mark()
        vdr.key("Back")
        wait(start, lambda m: "HOME_PERF warm=" in m)
        wait(start, lambda m: "HOME_PERF_ARTWORK " in m)
        active = False

    def run(label, action):
        print("\nSCENARIO", label, flush=True)
        start, ident = open_home()
        action()
        close_home()
        report(journal(start), ident, start[1])

    def scroll():
        time.sleep(args.dwell)
        for section in range(1, len(RAILS)):
            print("TARGET", section, RAILS[section], flush=True)
            vdr.key("Down", args.dwell)

    def scroll_fast_return():
        # Keep each view ID separate in report(); revisit the same rails
        # rather than aggregating their artwork into a single best result.
        for section in range(1, len(RAILS)):
            print("FAST_TARGET", section, RAILS[section], flush=True)
            vdr.key("Down", args.fast_dwell)
        time.sleep(args.dwell)
        for section in range(len(RAILS)-2, -1, -1):
            print("RETURN_TARGET", section, RAILS[section], flush=True)
            vdr.key("Up", args.fast_dwell)
        time.sleep(args.open_wait)

    def rapid():
        for key in ["Down"]*5+["Up"]*5:
            vdr.key(key, .30)
        time.sleep(args.dwell)

    def recordings():
        # Up from the fresh hero focuses sidebar item Home. Red then
        # opens the Suite recording browser, never confirms a timer.
        # Right leaves sidebar focus if it was retained in the browser.
        nonlocal recordings_return
        vdr.key("Up", .8)
        entry = mark()
        vdr.key("Red", args.dwell)
        wait(entry, lambda m: "HOME_TRACE " in m and
             fields(m).get("stage") == "flush_end")
        vdr.key("Right", .8)
        back = mark()
        vdr.key("Back")
        wait(back, lambda m: "HOME_RAIL_FRAME " in m and
             fields(m).get("section") == "0")
        recordings_return = "HOME_FRAME_VERIFIED_ENTRY_INFERRED"
        time.sleep(args.dwell)

    def music():
        nonlocal active, music_return
        print("\nSCENARIO music-module-return", flush=True)
        start, ident = open_home()
        time.sleep(1)
        leave = mark()
        # Explicit owner command, never activate an album or playback.
        vdr.send("PLUG mp3 MAIN")
        wait(leave, lambda m: "HOME_PERF_ARTWORK " in m)
        active = False
        report(journal(start), ident, start[1])
        time.sleep(args.dwell)
        vdr.key("Back", .8)
        start, ident = open_home()
        time.sleep(args.open_wait)
        close_home()
        report(journal(start), ident, start[1])
        music_return = "HOME_REOPEN_VERIFIED_OWNER_COMMAND_ACCEPTED"

    try:
        vdr.send("PLUG suiteosd PERF ON")
        if "warm" in selected:
            for i in range(3):
                run("warm-open-%d" % (i+1), lambda: time.sleep(args.open_wait))
        if "rapid" in selected:
            run("navigation-during-load", rapid)
        if "scroll" in selected:
            run("scroll-all", scroll)
        if "scroll-fast" in selected:
            run("scroll-fast-return", scroll_fast_return)
        if "recordings" in selected:
            run("recordings-module-return", recordings)
        if "music" in selected:
            if re.search(r"\bmp3 v", vdr.send("PLUG", 214)):
                music()
            else:
                music_return = "PLUGIN_MISSING"
        if "short" in selected:
            for i in range(3):
                run("short-open-%d" % (i+1), lambda: time.sleep(1))
    finally:
        if active:
            try:
                vdr.key("Back")
            except (OSError, RuntimeError) as e:
                print("CLEANUP_BACK_FAILED", e)
        try:
            print("TRACE_RESTORE", vdr.send("PLUG suiteosd PERF "+restore))
        except (OSError, RuntimeError) as e:
            print("TRACE_RESTORE_FAILED", e)
        print("PHYSICAL_TV_PRESENTATION=NOT_VERIFIED")
        print("COLD_AFTER_VDR_START=NOT_TESTED")
        print("RECORDINGS_RETURN=" + recordings_return)
        print("MUSIC_RETURN=" + music_return)


if __name__ == "__main__":
    main()
