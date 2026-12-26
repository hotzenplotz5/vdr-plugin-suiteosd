"""Run actual unmodified VDR + SuiteOSD against a disposable memory OSD and Core fixture.
No observer SVDRP requests are sent while measuring worker dispatch.
The fixture's held response simulates a slow API; no production timers/keys are added.
"""
import argparse
import collections
import hashlib
import html
import http.server
import json
import os
from pathlib import Path
import re
import queue
import shutil
import socket
import statistics
import struct
import subprocess
import threading
import time
import urllib.parse
import zlib

parser = argparse.ArgumentParser()
parser.add_argument("vdr", type=Path)
parser.add_argument("plugins", type=Path)
parser.add_argument("work", type=Path)
parser.add_argument("--recordings", type=int, default=0)
parser.add_argument("--size", choices=("1280x720","1920x1080","3840x2160"),default="1280x720")
parser.add_argument("--mode", choices=("both","fast","baseline"),default="both")
parser.add_argument("--epg-only", action="store_true",help="Independent native EPG and conflict-owner diagnostic")
parser.add_argument("--music-only", action="store_true",help="Independent native MP3 Home/genre/play dispatch diagnostic")
parser.add_argument("--genre-only", action="store_true",help="Actual shared film and music genre pixels on the native OSD")
parser.add_argument("--screenshots", type=Path,help="Independent native OSD PNG export directory")
args = parser.parse_args()
vdr, plugins, work = (p.resolve() for p in (args.vdr, args.plugins, args.work))
work.mkdir(parents=True, exist_ok=True)
def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data) & 0xffffffff)
# Real PNG decoder path, compact synthetic 400 x 600 portrait.
def portrait(rgb):
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB",400,600,8,2,0,0,0))
            + chunk(b"IDAT", zlib.compress((b"\0"+bytes(rgb)*400)*600))
            + chunk(b"IEND",b""))
png=portrait((32,128,176))
movie_pngs={i+101:portrait(rgb) for i,rgb in enumerate(
    [(224,24,32),(24,224,32),(224,224,32),(24,32,224),(224,32,224),(32,224,224),(144,112,48)])}
class Core(http.server.ThreadingHTTPServer):
    daemon_threads = True
    def __init__(self):
        super().__init__(("127.0.0.1",0), Handler)
        self.hold = False
        self.blocked = threading.Event()
        self.release = threading.Event()
        self.hold_detail_artwork = False
        self.detail_artwork_blocked = threading.Event()
        self.detail_artwork_release = threading.Event()
        self.requests = collections.Counter()
        self.response_bytes = collections.Counter()
        self.native_file = ""
        self.lock = threading.Lock()
        self.streams = {}
        self.recording_stream_ready = threading.Event()
        self.epoch = "fixture"
        self.sequence = 0
        self.offline = False
        self.metadata_title = "Papillon"
        self.fail_movie_detail = False
        self.movie_request_order = []
        self.movie_detail_attempted = threading.Event()
        self.movie_detail_blocked = threading.Event()
        self.movie_detail_release = threading.Event()
        self.fail_series_once = False
        self.movie_rail_reads = 0
        self.hold_movie_rail = False
        self.movie_rail_blocked = threading.Event()
        self.movie_rail_release = threading.Event()
        self.corrected_details = 0
        self.timer_fixture = None
    def update_recordings(self):
        assert self.recording_stream_ready.wait(15), "no recording SSE subscription"
        with self.lock:
            self.sequence += 1
            self.streams["recordings"].put(("update", {"backendId":"default",
                "daemonEpoch":self.epoch,"subscriptionSequence":self.sequence,
                "changedDomains":["recordings"]}))
    def reconnect_recordings(self):
        assert self.recording_stream_ready.wait(15), "no recording SSE subscription"
        with self.lock:
            self.recording_stream_ready.clear()
            self.epoch = "fixture-restarted"
            self.sequence = 0
            self.streams["recordings"].put(None)
    def close_streams(self):
        with self.lock:
            for stream in self.streams.values():
                stream.put(None)
class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *_): pass
    def do_GET(self):
        u = urllib.parse.urlsplit(self.path)
        q = urllib.parse.parse_qs(u.query)
        path = u.path
        with self.server.lock:
            self.server.requests[path] += 1
            movie_rail=path=="/api/v1/recordings" and q.get("view")==["movies"] and q.get("limit")==["12"]
            if movie_rail: self.server.movie_rail_reads+=1
            hold_movie_rail=movie_rail and self.server.hold_movie_rail
            if path.startswith(f"/api/v1/recordings/rec_{101:032x}"):
                self.server.movie_request_order.append(path)
        def reply(value, code=200, cache="no-store"):
            raw = value if isinstance(value, bytes) else json.dumps(value).encode()
            with self.server.lock:
                self.server.response_bytes["images" if isinstance(value,bytes) else "json"] += len(raw)
            try:
                self.send_response(code)
                self.send_header("Content-Type", "image/png" if isinstance(value,bytes) else "application/json")
                self.send_header("Cache-Control", cache)
                self.send_header("Content-Length", str(len(raw)))
                self.send_header("Connection","close")
                self.end_headers()
                self.wfile.write(raw)
            except (BrokenPipeError, ConnectionResetError):
                pass
            self.close_connection = True
        if self.headers.get("Authorization") != "VDR-Suite-Device fixture-credential.fixture-secret":
            return reply({"code":"authentication_required"},401)
        if path == "/api/v1/events":
            domain=q.get("domain",["recordings"])[0]
            messages=queue.Queue()
            with self.server.lock:
                epoch=self.server.epoch
                self.server.streams[domain]=messages
            def send(event,data):
                self.wfile.write(("event: "+event+"\ndata: "+json.dumps(data)+"\n\n").encode())
                self.wfile.flush()
            try:
                self.send_response(200)
                self.send_header("Content-Type","text/event-stream")
                self.send_header("Connection","close")
                self.end_headers()
                send("hello",{"backendId":"default","daemonEpoch":epoch,
                              "subscriptionSequence":0,"authorizedDomains":[domain]})
                if domain=="recordings": self.server.recording_stream_ready.set()
                while True:
                    try: message=messages.get(timeout=10)
                    except queue.Empty:
                        self.wfile.write(b": heartbeat\n\n")
                        self.wfile.flush()
                        continue
                    if message is None: break
                    send(*message)
            except (BrokenPipeError, ConnectionResetError):
                pass
            finally:
                with self.server.lock:
                    if self.server.streams.get(domain) is messages:
                        del self.server.streams[domain]
                        if domain=="recordings": self.server.recording_stream_ready.clear()
            self.close_connection=True
            return
        if hold_movie_rail:
            self.server.movie_rail_blocked.set()
            self.server.movie_rail_release.wait(12)
        if self.server.offline:
            return reply({"code":"backend_unavailable"},503)
        if self.server.hold:
            self.server.blocked.set()
            self.server.release.wait(12)
        if path=="/api/v1/search/recordings" and self.server.timer_fixture and q.get("query")==["Fixture Actor"]:
            return reply({"personProjectionVersion":1,"items":[{"kind":"recording","backendId":"default",
                "recordingId":f"rec_{1:032x}","title":"Actor recording fixture","matchedPerson":"Fixture Actor",
                "matchedRole":"actor","personKey":"fixture actor\nactor"}],
                "page":{"offset":0,"limit":20,"totalCount":1,"hasMore":False}})
        if path=="/api/v1/search/epg" and self.server.timer_fixture:
            good=self.server.timer_fixture
            stale={**good,"title":"Stale timer fixture",
                   "startTime":str(int(good["startTime"])+1)}
            return reply({"personProjectionVersion":1,"items":[good,stale],"page":{"offset":0,"limit":20,
                          "totalCount":2,"hasMore":False}})
        if path in ("/api/v1/epg/preferred-artwork","/api/v1/epg/artwork") and self.server.timer_fixture:
            return reply(png)
        if path.startswith("/api/v1/recordings/"):
            fields=path.split("/")
            rid=fields[4]
            if len(fields)==5:
                with self.server.lock:
                    fail_movie=self.server.fail_movie_detail and rid==f"rec_{101:032x}"
                if fail_movie:
                    self.server.movie_detail_blocked.set()
                    self.server.movie_detail_release.wait(12)
                    reply({"code":"backend_unavailable"},503)
                    self.server.movie_detail_attempted.set()
                    return
                if rid==f"rec_{301:032x}":
                    return reply({"recordingId":rid,"backendId":"default","title":"Der Bauernhof",
                                  "metadata":{"seriesTitle":"Battlestar Galactica","episodeTitle":"Der Bauernhof",
                                              "seasonNumber":2,"episodeNumber":5,"contentKind":"series"}})
                proof=""
                if q.get("nativeMatch")==["1"] and self.server.native_file:
                    # Only the first result maps to a real native file. The
                    # second has identical canonical title but a different proof.
                    name=self.server.native_file if rid==f"rec_{1:032x}" else self.server.native_file+".not-present"
                    proof=hashlib.sha256(f"suiteosd-native-match/1\ndefault\n{rid}\n{name}".encode()).hexdigest()
                with self.server.lock:
                    title=self.server.metadata_title
                    if title!="Papillon" and rid==f"rec_{1:032x}":
                        self.server.corrected_details+=1
                return reply({"recordingId":rid,"backendId":"default","title":"Fixture",
                              "nativeMatchProof":proof,
                              "metadata":{"providerTitle":title,"releaseDate":"1973-12-16","overview":"Native OSD test",
                                  "people":[{"name":"Fixture Actor","role":"actor","characterName":"Fixture Role","image":{"available":True,"artworkId":"d"*32,"width":400,"height":600}}],
                                  "preferredArtwork":{"available":True,"artworkId":"b"*32,"width":1920,"height":1080},
                                  "images":[{"orientation":"portrait","image":{"available":True,"artworkId":"a"*32,"width":400,"height":600}}]}})
            if len(fields)==6 and fields[5]=="artwork":
                return reply({"recordingId":rid,"backendId":"default","items":[
                    {"artworkId":"a"*32,"kind":"poster"},{"artworkId":"b"*32,"kind":"fanart"}]})
            if len(fields)==7:
                if self.server.hold_detail_artwork and fields[6] in ("a"*32,"b"*32) and "variant" not in q:
                    self.server.detail_artwork_blocked.set()
                    self.server.detail_artwork_release.wait(12)
                # Final Public API accepts the home variant on the binary
                # route; this fixture returns the same image bytes as Core.
                number=int(rid[4:],16)
                if number==103: return reply({"code":"artwork_unavailable"},503)
                if number in movie_pngs:
                    return reply(movie_pngs[number],cache="no-store" if number==102 else "private, max-age=300")
                return reply(png,cache="private, max-age=300")
        if path=="/api/v1/genres/recordings" and q.get("genreId")==["series"]:
            with self.server.lock:
                fail=self.server.fail_series_once
                self.server.fail_series_once=False
            if fail: return reply({"code":"backend_unavailable"},503)
            items=[{"recordingId":f"rec_{i:032x}","backendId":"default","title":f"Folge {i}",
                    "preferredArtworkId":"a"*32,
                    "cardMetadata":{"mediaType":"series","title":"Fixture Series","episodeName":f"Folge {i}",
                                    "seasonNumber":1,"episodeNumber":i},
                    "seriesGrouping":{"groupKey":"sg1_"+"a"*32,"folderTitle":"Fixture Series",
                                      "nativeMetadataAvailable":True}} for i in (1,2)]
            offset=int(q.get("offset",["0"])[0])
            limit=int(q.get("limit",["100"])[0])
            return reply({"items":items[offset:offset+limit],"page":{"totalCount":len(items),
                         "offset":offset,"limit":limit,"hasMore":offset+limit<len(items)}})
        if path=="/api/v1/recordings" and q.get("view")==["folders"]:
            items=[{"kind":"folder","folderId":"fld1_"+"a"*32,"name":"Fixture Folder","recordingCount":3},
                   {"kind":"recording","recordingId":f"rec_{1:032x}","backendId":"default","title":"Papillon",
                    "preferredArtworkId":"a"*32}]
            offset=int(q.get("offset",["0"])[0])
            limit=int(q.get("limit",["100"])[0])
            return reply({"items":items[offset:offset+limit],"page":{"totalCount":len(items),
                         "offset":offset,"limit":limit,"hasMore":offset+limit<len(items)}})
        if path in ("/api/v1/genres","/api/v1/genres/recordings"):
            items=([{"genreId":"drama","label":"Drama","count":2}] if path.endswith("/genres") else
                   [{"kind":"recording","recordingId":f"rec_{i:032x}","backendId":"default",
                     "title":"Papillon","durationSeconds":600} for i in (1,2)])
            offset=int(q.get("offset",["0"])[0])
            limit=int(q.get("limit",["30"])[0])
            return reply({"items":items[offset:offset+limit],"page":{"totalCount":len(items),
                          "offset":offset,"limit":limit,"hasMore":offset+limit<len(items)}})
        else:
            # For canonical search deliberately repeat the first page at
            # every offset: the client must detect the lack of new identities.
            ids=range(101,113) if q.get("view")==["movies"] else range(1,13)
            items=[{"kind":"recording","recordingId":f"rec_{i:032x}","backendId":"default",
                    "title":f"Fixture {i}","durationSeconds":600,"preferredArtworkId":"a"*32} for i in ids]
            if q.get("view")==["movies"]:
                # Papillon requires canonical detail despite existing artwork.
                # Rom already carries canonical compact metadata.
                items[0]["title"]="DE - Papillon (1973)"
                items[1]["title"]="DE - Rom (2005) (US)"
                items[1]["cardMetadata"]={"mediaType":"movie","title":"Rom"}
        if "recording-playback-sessions" in path:
            if self.server.visual_history:
                return reply({"backendId":"default","historyScope":"device","items":[{"recordingId":f"rec_{301:032x}","title":"Der Bauernhof","subtitle":"","positionSeconds":120,"durationSeconds":600,"completed":False}]})
            return reply({"backendId":"default","items":items})
        return reply({"items":items,"page":{"totalCount":100002,"offset":int(q.get("offset",["0"])[0]),
                            "limit":int(q.get("limit",["12"])[0]),"hasMore":True}})

trace_re=re.compile(r"HOME_TRACE mode=(\w+) id=(\d+) stage=(\w+) ns=(\d+)")
def measure(mode):
    folder=work/args.size/(mode+"-visual" if args.screenshots else mode+"-epg" if args.epg_only else mode+"-music" if args.music_only else mode)
    shots=args.screenshots.resolve()/args.size if args.screenshots else None
    if shots: shots.mkdir(parents=True,exist_ok=True)
    config=folder/"config"
    for name in ("config/plugins/suiteosd","cache","resource","video"):
        (folder/name).mkdir(parents=True,exist_ok=True)
    for name in ("sources.conf","channels.conf"):
        shutil.copyfile(vdr/name, config/name)
    visual_rows=[]
    if shots:
        logo_dir=folder/"logos"
        logo_dir.mkdir(exist_ok=True)
        for line in (config/"channels.conf").read_text().splitlines():
            if not line or line.startswith(":"): continue
            fields=line.split(":")
            if len(fields)!=13 or fields[3]!="S19.2E": continue
            ident=f"{fields[3]}-{fields[10]}-{fields[11]}-{fields[9]}"
            if fields[12]!="0": ident+="-"+fields[12]
            name=fields[0].split(";")[0]
            visual_rows.append((ident,name))
            # Own abstract test logos, not real broadcast brand artwork.
            base=" ".join(name.split(",")[0].lower().replace("/","~").split())
            if base and ".." not in base and "\\" not in base:
                n=len(visual_rows)
                color=("145f98","036b76","764293","8b5332")[n%4]
                (logo_dir/(base+".svg")).write_text(
                    f'<svg xmlns="http://www.w3.org/2000/svg" width="160" height="90" viewBox="0 0 160 90">'
                    f'<rect width="160" height="90" rx="8" fill="#{color}"/>'
                    f'<text x="80" y="58" font-family="sans-serif" font-size="37" text-anchor="middle" fill="white">TV {n:02d}</text></svg>')
            if len(visual_rows)>=24: break
    (config/"svdrphosts.conf").write_text("127.0.0.1\n")
    # Optional genuine native recording scan; no actual media is played.
    for i in range(args.recordings):
        rec=folder/"video"/f"Synthetic {i:06d}"/"2026-01-01.20.00.1-0.rec"
        rec.mkdir(parents=True,exist_ok=True)
        (rec/"info").write_text(f"T Synthetic {i:06d}\nD Disposable timing fixture\n")
        (rec/"00001.ts").touch()
    core=Core()
    core.fail_movie_detail=bool(shots)
    core.visual_history=bool(shots)
    if args.recordings:
        core.native_file=str(folder/"video"/"Synthetic 000000"/"2026-01-01.20.00.1-0.rec")
    server=threading.Thread(target=core.serve_forever,daemon=True)
    server.start()
    origin=f"http://127.0.0.1:{core.server_port}"
    # The actual native timer skin is exercised only in the fast 720p
    # fixture. Do not select or change the skin on a real system.
    search_owner_fixture=bool(shots) or args.epg_only or (mode=="fast" and args.recordings and args.size=="1920x1080")
    skin="OSDSkin = suiteosd\n" if shots or args.epg_only or (mode=="fast" and args.recordings and args.size in ("1280x720","1920x1080")) else ""
    capture_dir=shots/"device-capture" if shots else folder/"unused-screenshots"
    (config/"setup.conf").write_text(f"PrimaryDVB = 1\n{skin}suiteosd.CoreURL = {origin}\nsuiteosd.LivePreview = 1\nsuiteosd.ScreenshotDir = {capture_dir}\n")
    profile=config/"plugins/suiteosd/device-profiles.json"
    profile.write_text(json.dumps({origin:{"deviceId":"fixture-device","credentialId":"fixture-credential","secret":"fixture-secret"}}))
    profile.chmod(0o600)
    with socket.socket() as probe:
        probe.bind(("127.0.0.1",0))
        port=probe.getsockname()[1]
    command=[str(vdr/"vdr"),"-D-","--no-kbd","-c",str(config),"-v",str(folder/"video"),
             "--cachedir="+str(folder/"cache"),"--resdir="+str(folder/"resource"),"-E-",
             "-L",str(plugins),"-p",str(port),"-P","suiteosdtestoutput","-P","suiteosd"]
    if search_owner_fixture: command.extend(["-P","epgsearch"])
    if args.music_only or args.genre_only: command.extend(["-P","mp3"])
    env={**os.environ,"LC_ALL":"C.UTF-8","VDR_SUITEOSD_TIMING":mode,"SUITEOSD_TEST_SIZE":args.size}
    env.pop("SUITEOSD_SCREENSHOT_DIR",None)
    if args.genre_only:
        env["VDR_SUITE_CHANNEL_LOGO_ROOT"]=os.environ["SUITEOSD_GENRE_ARTWORK_ROOT"]
        env["SUITEOSD_TEST_GENRE_PIXELS"]="1"
    if shots:
        env["SUITEOSD_SCREENSHOT_DIR"]=str(shots)
        env["VDR_SUITE_CHANNEL_LOGO_ROOT"]=str(logo_dir)
        env.pop("VDR_SUITE_CHANNEL_LOGO_CACHE",None)
    process=subprocess.Popen(command,stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                             text=True,errors="replace",bufsize=1,env=env)
    cv=threading.Condition()
    traces=[]
    rail_frames=[]
    def observer():
        with (folder/"vdr.log").open("w") as log:
            for line in process.stdout:
                log.write(line);log.flush()
                if line.startswith("NATIVE_RESOURCE "): print(f"{mode} {line.strip()}",flush=True)
                if m:=trace_re.search(line):
                    with cv:
                        traces.append((int(m[2]),m[3],int(m[4])))
                        cv.notify_all()
                if "HOME_RAIL_FRAME " in line:
                    f=dict(re.findall(r"(\w+)=([\w-]+)",line))
                    with cv:
                        rail_frames.append(f)
                        cv.notify_all()
        with cv: cv.notify_all()
    reader=threading.Thread(target=observer,daemon=True)
    reader.start()
    def cursor():
        with cv: return len(traces)
    def until(label,predicate,timeout=35):
        with cv:
            ok=cv.wait_for(lambda:predicate(traces) or process.poll() is not None,timeout)
            assert ok and predicate(traces),(mode,label,process.poll(),traces[-20:])
    def stage(name,start=0):
        until(name,lambda t:any(s==name for _,s,_ in t[start:]))
    def rail_pixels(section):
        def found():
            return any(int(f["run"])>0 and int(f["section"])==section and
                int(f["artwork"])>0 and int(f["slots"])>=int(f["artwork"]) and
                int(f["ns"])>=int(f["compose_ns"]) for f in rail_frames)
        with cv:
            ok=cv.wait_for(lambda:found() or process.poll() is not None,15)
            assert ok and found(),("missing stable rail artwork frame",section,rail_frames[-8:])
    def svdrp_reply(line):
        with socket.create_connection(("127.0.0.1",port),timeout=5) as sock:
            sock.settimeout(10)
            with sock.makefile("rwb") as stream:
                def response():
                    rows=[]
                    while True:
                        raw=stream.readline()
                        assert raw, "SVDRP disconnected"
                        rows.append(raw[4:].decode(errors="replace").strip())
                        if len(raw)>=4 and raw[3:4]==b" ": return int(raw[:3]),rows
                assert response()[0]==220
                stream.write((line+"\r\n").encode());stream.flush()
                return response()
    def svdrp(line):
        return svdrp_reply(line)[0]
    def key(name):
        start=cursor()
        assert svdrp("HITK "+name)==250
        stage("key_enter",start)
    def open_home():
        start=cursor()
        entered=time.monotonic_ns()
        assert svdrp("PLUG suiteosd MAIN")==250
        stage("first_flush",start)
        if args.epg_only:
            # This independent EPG/owner probe needs the actual native
            # Home navigation surface, not the unrelated artwork benchmark.
            # Refresh after PUTE before waiting for a rendered live action.
            # The normal Home timing runs below retain their full barrier.
            refreshed=cursor()
            key("0")
            stage("fixture_home_current_programme",refreshed)
            return
        stage("initial_home_resolved",start)
        with cv:
            stamps={s:n for _,s,n in traces[start:] if s in ("main_menu_action","first_flush","initial_home_resolved")}
        print(f"NATIVE_HOME {mode} first_ms={(stamps['first_flush']-entered)/1e6:.3f} "
              f"plugin_first_ms={(stamps['first_flush']-stamps['main_menu_action'])/1e6:.3f} "
              f"initial_complete_ms={(stamps['initial_home_resolved']-entered)/1e6:.3f}",flush=True)
    def capture_visuals():
        # Real EPG records in the disposable VDR, with relative timestamps
        # and varied durations. No real broadcast, logos or copyrighted art.
        now=int(time.time())
        titles=("Morgenmagazin","Natur und Reisen","Wissenschaft heute",
                "Krimi am Vormittag","Kultur und Gesellschaft","Nachrichten",
                "Die Geschichte Europas – eine Reise durch die Jahrhunderte")
        rows=visual_rows
        assert len(rows)>=7,rows
        fixture=[]
        for i,(ident,name) in enumerate(rows):
            fixture.append(f"C {ident} {name}")
            stamp=now-900-(i%4)*120
            for j in range(12):
                duration=(1800,2700,3600,2400)[(i+j)%4]
                title=titles[(i+j)%len(titles)]
                fixture.extend((f"E {2000+i*20+j} {stamp} {duration} 50 FF",f"T {title}",
                                "S Synthetisches Testprogramm",
                                "D Diese Programmbeschreibung gehört ausschließlich zum isolierten visuellen VDR-Test. Sie dient der Kontrolle von Textumbrüchen, Fokus, Zeitachsen und Fernbedienung.", "e"))
                stamp+=duration
            fixture.append("c")
        epg=folder/"visual.epg"
        epg.write_text("\n".join(fixture)+"\n")
        assert svdrp("PUTE "+str(epg))==250
        manifest={"source_commit":os.environ.get("GITHUB_SHA","local"),"resolution":args.size,
                  "fixture_time":now,"fixture":"synthetic native EPG / Core / conflict-owner","screenshots":[]}
        def save_manifest():
            (shots/"manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n")
            cards=[]
            for item in sorted(manifest["screenshots"],key=lambda x:x["file"]):
                name=html.escape(item["file"],quote=True)
                cards.append(f'<figure><a href="{name}"><img src="{name}" loading="lazy" alt="{name}"></a><figcaption>{name}</figcaption></figure>')
            (shots/"index.html").write_text(
                '<!doctype html><meta charset="utf-8"><title>SuiteOSD native screenshots</title>'
                '<style>body{font:16px sans-serif;background:#101722;color:#e8eef5;margin:24px}'
                'main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(520px,100%),1fr));gap:20px}'
                'figure{margin:0}img{width:100%;height:auto;background:#202632}figcaption{padding:8px 0}</style>'
                f'<h1>Native SuiteOSD · {args.size}</h1><p>Synthetische Testdaten · {html.escape(manifest["source_commit"])}</p>'
                '<p>PNG anklicken für Originalauflösung. Live-TV ist nicht Teil des OSD-Puffers.</p>'
                '<main>'+''.join(cards)+'</main><p><a style="color:#9ad5ff" href="manifest.json">Manifest</a></p>')
        def snap(name,expected):
            deadline=time.monotonic()+15
            while True:
                code,reply=svdrp_reply("PLUG suiteosdtestoutput SNAP "+name+" "+expected)
                if code==250:break
                assert time.monotonic()<deadline,(name,code,reply)
                time.sleep(.15)
            path=shots/(name+".png")
            raw=path.read_bytes()
            assert raw[:8]==b"\x89PNG\r\n\x1a\n" and raw[12:16]==b"IHDR"
            dimensions=struct.unpack(">II",raw[16:24])
            assert dimensions==tuple(map(int,args.size.split("x"))),(name,dimensions)
            manifest["screenshots"].append({"file":path.name,"screen":expected,
                                            "sha256":hashlib.sha256(raw).hexdigest()})
            save_manifest()
            print(f"NATIVE_SCREENSHOT PASS {args.size} {path.name}",flush=True)
        def visual_home():
            start=cursor()
            assert svdrp("PLUG suiteosd MAIN")==250
            stage("first_flush",start)
        save_manifest()
        try:
            visual_home()
            code,reply=svdrp_reply("PLUG suiteosd SNAP")
            assert code==250,reply
            capture=Path(reply[0])
            assert capture.parent==capture_dir and capture.is_file(),reply
            raw=capture.read_bytes()
            assert raw[:8]==b"\x89PNG\r\n\x1a\n" and struct.unpack(">II",raw[16:24])==(2,2)
            before=set(capture_dir.glob("*.png"))
            assert svdrp("PLUG suiteosd SNAP")==250
            assert len(set(capture_dir.glob("*.png"))-before)==1
            print("NATIVE_DEVICE_SCREENSHOT PASS production SNAP with fixture provider, configured path and unique PNGs",flush=True)
            snap("01-home-cold","home")
            # Use Home's existing explicit refresh after injecting fixture EPG.
            # Unlike the general artwork-readiness benchmark, this waits for
            # an actual known programme rendered on the native Home surface.
            visual_start=cursor()
            key("0")
            stage("fixture_visual_home_program",visual_start)
            snap("01-home","home")
            def sidebar_key(name,expected,capture):
                start=cursor();key(name);stage("fixture_home_sidebar_"+expected,start);snap(capture,"home")
            sidebar_key("Up","icons","01g-home-sidebar-icons")
            sidebar_key("Left","expanded","01h-home-sidebar-expanded")
            sidebar_key("Right","icons","01i-home-sidebar-icons-return")
            sidebar_key("Right","hidden","01j-home-sidebar-hidden-return")
            print("NATIVE_SIDEBAR_PIXELS PASS hidden, icons, expanded, staged return",flush=True)
            key("Green");snap("03-epg-horizontal","horizontal")
            # Exercise a real group change against the fixture's native VDR
            # channels.conf (ARD und ZDF contains exactly two channels).
            before_group_channel=svdrp_reply("CHAN")
            key("0");key("Down");key("Down")
            snap("12b-sendergruppen-ard-zdf","groups-ard-zdf")
            key("Ok")
            snap("03c-epg-horizontal-gruppe","horizontal-ard-zdf")
            assert svdrp_reply("CHAN")==before_group_channel
            print("NATIVE_VISUAL_GROUP PASS two-channel filter and unchanged tuned channel",flush=True)
            # Restore a fresh all-channel timeline for the remaining views.
            key("Back");key("Green")
            key("Blue");snap("04-epg-vertikal","vertical")
            key("Blue");snap("02-epg-jetzt-und-gleich","live")
            key("Blue");snap("02b-epg-laeuft-jetzt","now")
            key("Blue");snap("02c-epg-als-naechstes","next")
            key("Blue");snap("05-senderprogramm","schedule")
            key("0");snap("12-sendergruppen","groups")
            key("Back");snap("05b-senderprogramm-nach-gruppen","schedule")
            key("Ok");snap("06-sendungsdetails","details")
            key("Red");snap("07-timer-anlegen","confirm")
            # Capture the other views before exercising the editor handoff,
            # which is an independent integration risk.
            key("Back");key("Back");key("Back")
            # Home's native recording and search entries.
            snap("01b-home-nach-epg","home")
            key("Up")
            for _ in range(3):key("Down")
            key("Ok");snap("11-aufnahmen","recordings")
            key("Back")
            key("Up")
            for _ in range(11):key("Down")
            key("Ok");snap("09-suche","search")
            key("Ok");key("Red");snap("10-suchergebnisse","results")
            key("Back")
            key("Up")
            for _ in range(4):key("Down")
            key("Yellow");snap("13-timerkonflikte","conflicts")
            assert svdrp("HITK Back")==250
            visual_home()
            key("Green");snap("03b-epg-vor-editor","horizontal")
            for _ in range(5):key("Blue")
            snap("05c-senderprogramm-vor-editor","schedule")
            key("Red");snap("07b-timer-vor-editor","confirm")
            key("Green");snap("08-timer-editor","editor")
            assert svdrp("HITK Back")==250
            # Return path is deliberately the actual native editor handoff.
            snap("06b-sendungsdetails-nach-editor","details")
            assert svdrp("LSTT ID")==550,"visual fixture unexpectedly created a timer"
            # Inspect the canonical titles on real Home focus and poster
            # surfaces. No recording paths or identities are renamed.
            key("Back");key("Back")
            start=cursor()
            key("Back");stage("close_end",start)
            visual_home()
            visual_start=cursor()
            key("0");stage("fixture_visual_home_program",visual_start)
            start=cursor()
            entered=time.monotonic_ns()
            for _ in range(6):key("Down")
            stage("fixture_movie_posters_flushed",start)
            with cv:
                visible=next(ns for _,s,ns in traces[start:] if s=="fixture_movie_posters_flushed")
            assert core.movie_detail_blocked.wait(15),"deferred detail request not reached"
            assert not core.movie_detail_attempted.is_set(),"detail returned before visible poster fixture"
            print(f"NATIVE_ARTWORK_WHILE_DETAIL_BLOCKED PASS visible_ms={(visible-entered)/1e6:.3f} {args.size}",flush=True)
            core.movie_detail_release.set()
            # The first Papillon detail failed while its exact artwork was
            # displayed. Existing SSE invalidation must recover the title
            # in the same OSD/cache without a new navigation key.
            assert core.movie_detail_attempted.wait(15),"missing deferred detail attempt"
            with core.lock:
                assert "/artwork/" in core.movie_request_order[0],core.movie_request_order
                prior_detail_reads=core.requests.get(f"/api/v1/recordings/rec_{101:032x}",0)
                assert prior_detail_reads>0,"missing failed detail attempt"
                cacheable_path=f"/api/v1/recordings/rec_{101:032x}/artwork/"+"a"*32
                cacheable_reads=core.requests[cacheable_path]
                movie_rail_reads=core.movie_rail_reads
                core.fail_movie_detail=False
                core.hold_movie_rail=True
            start=cursor()
            core.update_recordings()
            assert core.movie_rail_blocked.wait(15),"movie rail GET not held"
            # Two hints while one GET is active must produce one replacement,
            # not one GET per event or one request for each old projection.
            for _ in range(2):
                revision_start=cursor()
                core.update_recordings()
                stage("recording_revision_readback",revision_start)
            with core.lock: core.hold_movie_rail=False
            core.movie_rail_release.set()
            stage("poster_revision_cache_hit",start)
            stage("fixture_home_papillon",start)
            with core.lock:
                assert core.requests.get(f"/api/v1/recordings/rec_{101:032x}",0)>prior_detail_reads
                assert core.requests[cacheable_path]==cacheable_reads,(cacheable_path,core.requests[cacheable_path],cacheable_reads)
                assert core.movie_rail_reads==movie_rail_reads+2,(movie_rail_reads,core.movie_rail_reads)
            print("NATIVE_HOME_REVISION_CACHE PASS exact private poster retained, canonical metadata refreshed",flush=True)
            print("NATIVE_HOME_RAIL_COALESCE PASS one held read and one replacement for three hints",flush=True)
            snap("01c-home-filme-papillon","home")
            start=cursor()
            key("Right");stage("fixture_home_rom",start)
            snap("01d-home-filme-rom","home")
            with core.lock:
                assert core.requests.get(f"/api/v1/recordings/rec_{101:032x}",0)>0,"missing canonical detail fallback"
                assert not core.requests.get(f"/api/v1/recordings/rec_{102:032x}",0),"compact canonical title fetched unnecessary detail"
                assert core.movie_rail_reads==movie_rail_reads+2,"navigation reloaded unchanged movie rail"
            start=cursor()
            for _ in range(3):key("Up")
            stage("fixture_history_series_flushed",start)
            snap("01e-home-weiterschauen-serie","home")
            start=cursor()
            for _ in range(8):key("Down")
            stage("fixture_history_series_flushed",start)
            snap("01f-home-zuletzt-angesehen-serie","home")
            print("NATIVE_ARTWORK_FIRST PASS exact artwork request before optional canonical detail; SSE recovery",flush=True)
            print("NATIVE_VISUAL_CANONICAL_TITLES PASS raw recording titles, canonical focus and no redundant compact-title read",flush=True)
        except Exception as error:
            manifest["error"]=str(error)
            raise
        finally:
            save_manifest()
        print(f"NATIVE_SCREENSHOT_SET PASS {args.size} {len(manifest['screenshots'])} captures",flush=True)

    def check_epg_schedule(channel,start_time):
        # Home's direct remote actions: use the same local future event,
        # with a real current event on its channel. No production timer.
        current_start=int(time.time())-60
        current_epg=folder/"home-current-fixture.epg"
        current_epg.write_text(f"C {channel} RTL Television\nE 12346 {current_start} {start_time-current_start} 50 FF\n"
                               "T Suite current fixture\nD Native Home remote test\ne\nc\n")
        assert svdrp("PUTE "+str(current_epg))==250
        local=time.localtime()
        tomorrow=int(time.mktime((local.tm_year,local.tm_mon,local.tm_mday+1,12,0,0,0,0,-1)))
        tomorrow_epg=folder/"home-tomorrow-fixture.epg"
        tomorrow_epg.write_text(f"C {channel} RTL Television\nE 12347 {tomorrow} 1800 50 FF\n"
                                "T Suite tomorrow fixture\nD Channel schedule test\ne\nc\n")
        assert svdrp("PUTE "+str(tomorrow_epg))==250
        open_home()
        if not args.epg_only:
            key("0")  # explicit native snapshot refresh after PUTE
        channel_before=svdrp_reply("CHAN")
        start=cursor()
        key("Yellow");stage("fixture_schedule_today",start)
        # Both earlier events can intersect tomorrow, including the
        # current event that ends at start_time after midnight.
        midnight=int(time.mktime((local.tm_year,local.tm_mon,local.tm_mday+1,0,0,0,0,0,-1)))
        start=cursor()
        key("Yellow")
        for end in (start_time,start_time+1800):
            if end>midnight:
                key("Down")
        stage("fixture_schedule_tomorrow",start)
        stage("fixture_epg_key_pixels",start)
        start=cursor()
        key("0");stage("fixture_epg_groups",start)
        key("Right");key("Down");key("Left")
        start=cursor()
        key("Back");stage("fixture_schedule_tomorrow",start)
        start=cursor()
        key("0");stage("fixture_epg_groups",start)
        start=cursor()
        key("Ok");stage("fixture_schedule_tomorrow",start)
        assert svdrp_reply("CHAN")==channel_before
        print("NATIVE_EPG_GROUPS PASS preview, cancel, apply and selected event/tuned channel preserved",flush=True)
        # Exercise the actual EPG owner, not the Home/Search timer path.
        # Only the disposable VDR is mutated; this event is in the future.
        start=cursor()
        key("Red");stage("fixture_epg_timer_confirm",start)
        key("Back");key("Back")
        assert svdrp("LSTT ID")==550,"cancelled EPG timer was created"
        start=cursor()
        key("Red");stage("fixture_epg_timer_confirm",start)
        key("Ok");stage("fixture_timer_created",start)
        epg_code,epg_rows=svdrp_reply("LSTT ID")
        assert epg_code==250 and len(epg_rows)==1 and channel in epg_rows[0] and "Suite tomorrow fixture" in epg_rows[0],epg_rows
        start=cursor()
        key("Back");stage("fixture_schedule_timer_present",start)
        stage("fixture_schedule_tomorrow",start)
        # Delete externally, then wait for the real native revision readback
        # while the EPG stays open; no input is injected to wake the refresh.
        start=cursor()
        assert svdrp("DELT "+epg_rows[0].split(" ",1)[0])==250
        assert svdrp("LSTT ID")==550
        stage("fixture_schedule_timer_absent",start)
        stage("fixture_schedule_tomorrow",start)
        print("NATIVE_EPG_TIMER PASS colored footer pixels, cancel, create, native LSTT, external delete and stable selected event",flush=True)
        # Green in the confirmation must open VDR's real cMenuEditTimer.
        # The editor owns its keys; do not wait for Suite key_enter here.
        start=cursor()
        key("Red");stage("fixture_epg_timer_confirm",start)
        start=cursor()
        key("Green");stage("fixture_native_timer_editor",start)
        start=cursor()
        assert svdrp("HITK Back")==250
        stage("fixture_epg_timer_return",start)
        assert svdrp("LSTT ID")==550,"cancelled native EPG editor created a timer"
        start=cursor()
        key("Back");stage("fixture_schedule_tomorrow",start)
        start=cursor()
        key("Red");stage("fixture_epg_timer_confirm",start)
        start=cursor()
        key("Green");stage("fixture_native_timer_editor",start)
        start=cursor()
        assert svdrp("HITK Ok")==250
        stage("fixture_epg_timer_return",start)
        editor_code,editor_rows=svdrp_reply("LSTT ID")
        assert editor_code==250 and len(editor_rows)==1 and channel in editor_rows[0] and "Suite tomorrow fixture" in editor_rows[0],editor_rows
        start=cursor()
        key("Back");stage("fixture_schedule_timer_present",start)
        stage("fixture_schedule_tomorrow",start)
        start=cursor()
        assert svdrp("DELT "+editor_rows[0].split(" ",1)[0])==250
        stage("fixture_schedule_timer_absent",start)
        print("NATIVE_EPG_EDITOR PASS actual VDR editor, cancel, save, LSTT, selected event return and external delete",flush=True)
        start=cursor()
        key("Green")
        # Day change selects the first event of today; the current event
        # is the first fixture on this channel.
        stage("fixture_schedule_today",start)
        start=cursor()
        key("Back");stage("fixture_home_live_hint",start)
        assert svdrp_reply("CHAN")==channel_before
        print("NATIVE_CHANNEL_SCHEDULE PASS Yellow shortcut, tomorrow, today, Back and unchanged tuned channel",flush=True)
    def check_conflict_owner():
        # No epgsearchonly wrapper is loaded. A real VDR menu from the
        # named owner must open, not its general MainMenuAction.
        core.hold=False
        open_home()
        key("Up")
        for _ in range(5): key("Down")
        start=cursor()
        key("Ok");stage("fixture_epgsearch_direct",start)
        start=cursor()
        assert svdrp("HITK Ok")==250
        stage("fixture_epgsearch_child",start)
        start=cursor()
        assert svdrp("HITK Back")==250
        stage("fixture_epgsearch_direct",start)
        assert svdrp("HITK Back")==250
        open_home()
        key("Up")
        for _ in range(4): key("Down")
        start=cursor()
        key("Yellow");stage("fixture_epgsearch_conflicts",start)
        stage("fixture_epgsearch_conflict_preview",start)
        assert svdrp("HITK Back")==250
        open_home() # consumed handoff must not reopen the owner menu
        print("NATIVE_EPGSEARCH_HANDOFF PASS direct service, child menu, conflict menu, one-shot return",flush=True)
    try:
        # This is an external observer, not a remote input used to wake a worker.
        stage("snapshot_submit")
        code, rows = svdrp_reply("PLUG suiteosdtestoutput SCRP")
        assert code == 250, rows
        print("NATIVE_SCRAPER_EPISODE_OUTPUTS PASS localized-name fallback and absent episode data",flush=True)
        if args.genre_only:
            assert svdrp_reply("PLUG suiteosd PERF OFF")== (250,["HOME_TRACE=OFF"])
            assert svdrp_reply("PLUG suiteosd PERF STATUS")== (250,["HOME_TRACE=OFF"])
            assert svdrp_reply("PLUG suiteosd PERF ON")== (250,["HOME_TRACE=ON"])
            core.release.set();core.detail_artwork_release.set()
            start=cursor()
            assert svdrp("PLUG suiteosd MAIN")==250
            stage("first_flush",start)
            for _ in range(8): key("Down")
            stage("fixture_film_genre_pixels",start)
            rail_pixels(8)
            start=cursor()
            for _ in range(6): key("Down")
            stage("fixture_music_genre_pixels",start)
            rail_pixels(14)
            print("NATIVE_GENRE_PIXELS PASS original film and music SVGs in actual composited OSD frames",flush=True)
            return
        if args.music_only:
            core.release.set();core.detail_artwork_release.set()
            def select_music(section):
                start=cursor()
                assert svdrp("PLUG suiteosd MAIN")==250
                stage("first_flush",start)
                for _ in range(section): key("Down")
                stage("music_home_rail_ready",start)
                deadline=time.monotonic()+15
                while True:
                    code,rows=svdrp_reply("PLUG mp3 STAT")
                    assert code==250,rows
                    counts=re.search(r"submitted=(\d+) completed=(\d+)",rows[0])
                    if counts and int(counts[1])==int(counts[2]):break
                    assert time.monotonic()<deadline,rows
                    time.sleep(.1)
                time.sleep(.3)
            def play(expected):
                start=cursor();key("Ok");stage("close_end",start)
                code,rows=svdrp_reply("PLUG mp3 STAT")
                assert code==250 and "played="+expected in rows[0],rows
            start=cursor()
            select_music(13)
            stage("music_artwork_ready",start)
            rail_pixels(13)
            code,rows=svdrp_reply("PLUG mp3 STAT")
            assert code==250 and "busy=1" in rows[0] and re.search(r"artwork=[1-9]",rows[0]),rows
            print("NATIVE_MUSIC_ALBUM_ARTWORK PASS busy retry and decoded native cover",flush=True)
            key("Right");play("album")
            select_music(14)
            start=cursor();key("Ok");stage("music_home_rail_ready",start);play("track:703")
            select_music(15);play("track:702")
            select_music(16);play("playlist:903")
            print("NATIVE_MUSIC_HOME PASS album alias, genre-filtered track, favorite, playlist and VDR menu close",flush=True)
            return
        if shots:
            capture_visuals()
            return
        if args.epg_only:
            channel="S19.2E-1-1089-12003"
            start_time=int(time.time())+7200
            epg_file=folder/"epg-only-future.epg"
            epg_file.write_text(f"C {channel} RTL Television\nE 12345 {start_time} 1800 50 FF\n"
                                "T Suite timer fixture\nD Independent native EPG diagnostic\ne\nc\n")
            assert svdrp("PUTE "+str(epg_file))==250
            assert svdrp("LSTT ID")==550
            check_epg_schedule(channel,start_time)
            start=cursor()
            key("Back");stage("close_end",start)
            check_conflict_owner()
            print("NATIVE_EPG_ONLY PASS independent native EPG, timer and conflict owner diagnostic",flush=True)
            return
        if skin:
            # The startup channel display owns the default OSD until VDR
            # closes it. A dummy OSD cannot prove native replay pixels.
            deadline = time.monotonic() + 15
            while True:
                code, rows = svdrp_reply("PLUG suiteosdtestoutput REPL")
                if code != 450:
                    break
                assert time.monotonic() < deadline, rows
                time.sleep(.15)
            assert code == 250, rows
            print("NATIVE_REPLAY_MARKS PASS rendered native marks and removal", flush=True)
        open_home()
        # Real navigation, not a synthetic worker wakeup. Test both native
        # animation directions and a second key during a pending transition.
        start=cursor()
        key("Right")
        stage("home_hero_begin",start)
        key("Left")
        stage("home_hero_end",start)
        until("both hero transitions finish",lambda t:sum(s=="home_hero_end" for _,s,_ in t[start:])>=2)
        if mode=="baseline":
            # Real VDR channel readback and native OSD lifetime; synthetic
            # tuner/output and ZapCache service, no transport stream or HDMI.
            assert svdrp("PLUG suiteosdtestoutput ZSEL on")==250
            assert svdrp("PLUG suiteosdtestoutput ZTUN on")==250
            assert svdrp("PLUG suiteosdtestoutput ZFRM on")==250
            def zap_selected():
                code,rows=svdrp_reply("PLUG suiteosdtestoutput ZSEL")
                assert code==250,rows
                return int(rows[0])
            def video_state():
                code,rows=svdrp_reply("PLUG suiteosdtestoutput ZTUN")
                assert code==250,rows
                return tuple(map(int,rows[0].split()))
            def tuned_channel():
                code,rows=svdrp_reply("CHAN")
                assert code==250,rows
                return int(rows[0].split()[0])
            channel_before=tuned_channel()
            scaled,restores=video_state()
            assert scaled==1
            start=cursor()
            key("Right")
            stage("hero_zap_switched",start)
            stage("flush_end",start)
            selected=tuned_channel()
            assert selected!=channel_before
            assert zap_selected()==0
            assert video_state()==(1,restores)
            # The fixture has accepted the channel but withheld a fresh frame.
            # Require the actual placeholder draw/flush after the switch trace.
            def after_switch(traces):
                stages=[s for _,s,_ in traces[start:]]
                if "hero_zap_switched" not in stages:return []
                return stages[stages.index("hero_zap_switched")+1:]
            until("new channel covered until first frame",lambda t:"fixture_hero_frame_covered" in after_switch(t))
            with cv:
                assert "fixture_hero_frame_open" not in after_switch(traces)
                assert "fixture_hero_frame_invalid" not in after_switch(traces)
            opened=cursor()
            assert svdrp("PLUG suiteosdtestoutput ZFRM ready")==250
            stage("hero_frame_ready",opened)
            stage("fixture_hero_frame_open",opened)
            print("NATIVE_HERO_FRAME_GATE PASS actual native placeholder/transparent rectangle flush with withheld mock commit",flush=True)
            # Keep two consecutive real switches in flight at the preview
            # level. A ready bit from the superseded generation cannot open
            # the newest selection. The fixture publishes no transport data.
            start=cursor()
            key("Left")
            stage("hero_zap_switched",start)
            until("reverse switch covered",lambda t:"fixture_hero_frame_covered" in after_switch(t))
            assert tuned_channel()==channel_before and video_state()==(1,restores)
            code,rows=svdrp_reply("PLUG suiteosdtestoutput ZFRM")
            assert code==250 and not (int(rows[0])&1),rows
            superseded=int(rows[0])
            start=cursor()
            key("Right")
            stage("hero_zap_switched",start)
            until("second switch covered",lambda t:"fixture_hero_frame_covered" in after_switch(t))
            assert tuned_channel()==selected and video_state()==(1,restores)
            code,rows=svdrp_reply("PLUG suiteosdtestoutput ZFRM")
            assert code==250 and int(rows[0])==superseded+2,rows
            # Simulate the readback from the immediately preceding generation,
            # without changing the generation owned by SetChannelDevice.
            stale=cursor()
            assert svdrp("PLUG suiteosdtestoutput ZFRM stale")==250
            until("stale frame state queried",lambda t:any(s=="fixture_hero_stale_read" for _,s,_ in t[stale:]))
            with cv:
                assert "fixture_hero_frame_open" not in after_switch(traces)
                assert "fixture_hero_frame_invalid" not in after_switch(traces)
            opened=cursor()
            assert svdrp("PLUG suiteosdtestoutput ZFRM ready")==250
            stage("hero_frame_ready",opened)
            stage("fixture_hero_frame_open",opened)
            assert tuned_channel()==selected and video_state()==(1,restores)
            print("NATIVE_HERO_SUPERSEDED_FRAME PASS reverse/forward switch, stale generation rejected, newest frame opened",flush=True)
            assert svdrp("PLUG suiteosdtestoutput ZFRM off")==250
            # EPG keeps its old, non-mutating selection/ready contract.
            start=cursor()
            key("Yellow");stage("flush_end",start)
            start=cursor()
            key("Right");stage("fixture_zap_ready",start)
            assert zap_selected()>0 and zap_selected()!=selected
            assert tuned_channel()==selected
            start=cursor()
            key("Back");stage("fixture_home_live_hint",start)
            assert zap_selected()==0 and tuned_channel()==selected
            # The normal native switch is not dependent on the optional service.
            assert svdrp("PLUG suiteosdtestoutput ZSEL off")==250
            start=cursor()
            key("Left");stage("hero_zap_switched",start)
            assert tuned_channel()==channel_before
            assert video_state()[0]==1
            # No available tuner: preserve the channel and menu.
            assert svdrp("PLUG suiteosdtestoutput ZTUN off")==250
            start=cursor()
            key("Right");stage("hero_zap_unavailable",start)
            assert tuned_channel()==channel_before and video_state()[0]==1
            start=cursor()
            key("Left");stage("flush_end",start)
            assert tuned_channel()==channel_before
            start=cursor()
            key("Ok");stage("close_end",start)
            assert video_state()[0]==0
            assert zap_selected()==0
            open_home()
            print("NATIVE_ZAPCACHE PASS real native channel readback, OSD/scale lifetime, EPG selection, absent service and unavailable tuner; simulated provider",flush=True)
        # Down to EPG next starts the first vertical animation. A third
        # immediate Down intentionally cancels that strip, so measure the
        # settled transition before proceeding to Continue.
        start=cursor()
        key("Down")
        key("Down")
        stage("home_rows_begin",start)
        stage("home_rows_end",start)
        key("Down")
        until("six public poster completions",lambda t:len({i for i,s,_ in t if s=="poster_submit"}&
                  {i for i,s,_ in t if s=="take"})>=6,60)
        for k in ("Right","Right","Left"): key(k)
        if mode=="fast":
            # Fail the initial series read, even if it is adjacent lookahead.
            with core.lock: core.fail_series_once=True
            # Movies precede series at section 6, as in Web Home. One artwork returns 503.
            start=cursor()
            for _ in range(3): key("Down")
            until("six movie posters in actual composed frame",
                  lambda t:any(s=="fixture_movie_posters_flushed" for _,s,_ in t[start:]),60)
            with core.lock:
                assert any(f"rec_{103:032x}/artwork/" in path for path in core.requests),"failed artwork was not requested"
                assert not any(path==f"/api/v1/recordings/rec_{i:032x}/artwork" for i in range(101,107) for path in core.requests),"compact artwork unexpectedly needed a manifest"
            print("NATIVE_MOVIE_POSTERS PASS six different visible pixels with one failed artwork",flush=True)
            # Series is section 7. The existing collection navigation must
            # open the canonical group and its season without another query.
            key("Down")
            stage("rail_retry_visible",start)
            stage("series_rail_ready",start)
            print("NATIVE_SERIES_RETRY PASS visible recovery after HTTP 503",flush=True)
            start=cursor()
            key("Ok");stage("series_collection_open",start)
            key("Ok");stage("series_season_open",start)
            key("Back");key("Back")
            print("NATIVE_SERIES_NAV PASS canonical group and season opened by remote keys",flush=True)
            for _ in range(2): key("Down")
            stage("folder_rail_ready")
            start=cursor()
            key("Ok");stage("root_collection_open",start)
            key("Back")
            print("NATIVE_ROOT_NAV PASS canonical root recording group opened by remote keys",flush=True)
        start=cursor()
        key("Back")
        stage("close_end",start)
        open_home()  # same native caches, different menu lifecycle
        if args.recordings and mode=="fast" and args.size=="1280x720":
            # Exercise native recording browser -> canonical genre -> exact
            # recording identity -> detail + both decoded images, via VDR keys.
            # VDR intercepts kRecordings in its own main loop. Enter the
            # Suite browser via the real Home sidebar, not the classic menu.
            for k in ("Up","Down","Down","Down","Ok"): key(k)
            start=cursor()
            key("Right")
            stage("genre_facets_published",start)
            key("Down")
            start=cursor()
            key("Ok")
            stage("genre_members_published",start)
            stage("genre_unmatched",start)

            start=cursor()
            core.hold_detail_artwork=True
            key("Ok")
            stage("recording_detail_canonical",start)
            assert core.detail_artwork_blocked.wait(3),"detail image request not started"

            until("canonical title in reserved poster layout while binary response held",
                  lambda t:any(s=="fixture_original_title_flushed" for _,s,_ in t[start:]),2)
            core.hold_detail_artwork=False
            core.detail_artwork_release.set()
            stage("recording_detail_artwork_ready",start)
            print("NATIVE_DETAIL_FIRST PASS canonical title flushed while image request was held",flush=True)
            stage("recording_portrait_ready",start)
            print("NATIVE_GENRE_DETAIL PASS exact identity, rejected mismatched same title, poster, fanart and decoded person portrait",flush=True)
            # A manual metadata correction is represented by a new Core detail
            # and the existing recording invalidation. No observer key wakes it.
            with core.lock: core.metadata_title="Papillon (corrected fixture)"
            start=cursor()
            core.update_recordings()
            stage("recording_detail_canonical",start)
            stage("recording_detail_artwork_ready",start)
            stage("fixture_corrected_title_flushed",start)
            with core.lock: assert core.corrected_details>0,"no corrected detail read"
            print("NATIVE_SSE_UPDATE PASS corrected title flushed and both images reloaded without key",flush=True)
            # Simulate backend unavailable, not device permission revocation.
            core.offline=True
            start=cursor()
            core.update_recordings()
            stage("recording_detail_native",start)
            until("native fallback title flushed after completed read",lambda t:
                  any(s=="fixture_native_title_flushed" for _,s,_ in
                      t[next((i+1 for i,(_,s,_) in enumerate(t[start:],start)
                              if s=="recording_detail_native"),len(t)):]))
            key("Back")
            stage("genre_read_failed",start)
            print("NATIVE_OFFLINE PASS HTTP 503 native fallback and browser navigation",flush=True)
            # A new daemon hello is the existing one-shot resync trigger.
            core.offline=False
            start=cursor()
            core.reconnect_recordings()
            assert core.recording_stream_ready.wait(15),"recording stream did not reconnect"
            stage("genre_members_published",start)
            stage("genre_unmatched",start)
            start=cursor()
            key("Ok")
            stage("recording_detail_canonical",start)
            stage("recording_detail_artwork_ready",start)
            stage("fixture_corrected_title_flushed",start)
            print("NATIVE_SSE_RECONNECT PASS new epoch and canonical membership/detail",flush=True)
            for _ in range(3): key("Back")
        # A new menu's no-store rail read will be held by the fixture.
        start=cursor()
        key("Back");stage("close_end",start)
        core.hold=True
        start=cursor()
        assert svdrp("PLUG suiteosd MAIN")==250
        stage("first_flush",start)
        # Trigger actual navigation; no synthetic wakeup keys.
        for _ in range(3): key("Down")
        assert core.blocked.wait(15), "no held read"
        # While an HTTP request is still held by the fixture, require a real
        # key and its actual first flush, then close before releasing the HTTP.
        start=cursor()
        began=time.monotonic_ns()
        key("Up")
        stage("dpad_flush",start)
        key_ms=(time.monotonic_ns()-began)/1e6
        start=cursor()
        began=time.monotonic_ns()
        key("Back")
        stage("close_end",start)
        close_ms=(time.monotonic_ns()-began)/1e6
        core.release.set()
        print(f"NATIVE_HELD_HTTP {mode} {args.size} key_to_flush_ms={key_ms:.3f} close_ms={close_ms:.3f}",flush=True)
        assert key_ms<2000 and close_ms<2000, (key_ms,close_ms)
        with cv: sample=list(traces)
        by_id=collections.defaultdict(dict)
        for i,s,n in sample:
            if i: by_id[i][s]=n
        # Existing monotonic traces distinguish frame generation, draw and
        # flush costs without a new runtime profiler or CI threshold.
        for label in ("frame","draw","flush","hero_prep","rows_prep","hero_settle","rows_settle","scraper_service","scraper_lock_scope","decode","scale"):
            starts=collections.defaultdict(list)
            times=[]
            for ident,stage_name,ns in sample:
                if stage_name==label+"_begin": starts[ident].append(ns)
                elif stage_name==label+"_end" and starts[ident]:
                    times.append((ns-starts[ident].pop())/1e6)
            if times:
                ordered=sorted(times)
                print(f"NATIVE_STAGE {mode} {args.size} {label} count={len(times)} "
                      f"p50_ms={statistics.median(times):.3f} p95_ms={ordered[(95*len(times)+99)//100-1]:.3f} max_ms={max(times):.3f}",flush=True)
        # A later key supersedes an earlier key that did not redraw. Pair only
        # the first actual flush of a D-pad action, including interrupted animation.
        dpad_start=None
        dpad_times=[]
        for _,stage_name,ns in sample:
            if stage_name=="key_enter": dpad_start=None
            elif stage_name=="dpad_enter": dpad_start=ns
            elif stage_name=="dpad_flush" and dpad_start is not None:
                dpad_times.append((ns-dpad_start)/1e6)
                dpad_start=None
        if dpad_times:
            ordered=sorted(dpad_times)
            print(f"NATIVE_DPAD {mode} {args.size} count={len(ordered)} "
                  f"p50_ms={statistics.median(ordered):.3f} p95_ms={ordered[(95*len(ordered)+99)//100-1]:.3f} "
                  f"max_ms={ordered[-1]:.3f}",flush=True)
        grouped=collections.defaultdict(list)
        for stages in by_id.values():
            kinds=[s for s in stages if s.endswith("_submit")]
            if len(kinds)!=1 or not {"worker_start","worker_return","take"}<=stages.keys():
                continue
            k=kinds[0]
            a,b,c,d=[stages[s] for s in (k,"worker_start","worker_return","take")]
            assert a<=b<=c<=d,(k,stages)
            grouped[k].append(((b-a)/1e6,(c-b)/1e6,(d-c)/1e6))
        assert grouped["poster_submit"],"no actual native poster delivery"
        with core.lock:
            searches=core.requests["/api/v1/search/recordings"]
            # The fixture contains just 12 repeated candidate identities, not
            # an unbounded library. Guard the existing diagnostic against the
            # historical thousands of requests on repeated pages.
            assert searches<=24, f"repeated canonical search: {searches} requests"
            print(f"NATIVE_CANONICAL_SEARCH requests={searches}",flush=True)
            print(f"NATIVE_HTTP {mode} {args.size} requests={sum(core.requests.values())} "
                  f"image_body_bytes={core.response_bytes['images']} json_body_bytes={core.response_bytes['json']}",flush=True)
        for k,rows in sorted(grouped.items()):
            print(f"NATIVE_DISPATCH {mode} {k} count={len(rows)} "
                  f"worker_start_p50_ms={statistics.median(r[0] for r in rows):.3f} "
                  f"worker_p50_ms={statistics.median(r[1] for r in rows):.3f} "
                  f"dispatch_p50_ms={statistics.median(r[2] for r in rows):.3f} "
                  f"dispatch_p95_ms={sorted(r[2] for r in rows)[(95*len(rows)+99)//100-1]:.3f} "
                  f"dispatch_max_ms={max(r[2] for r in rows):.3f}",flush=True)
        if mode=="fast" and args.recordings and args.size=="1280x720":
            # Use only the disposable VDR, real EPG event, remote keys and
            # authoritative native LSTT readback. This is outside the timings.
            core.hold=False
            channel="S19.2E-1-1089-12003" # first channel in VDR 2.8.4 channels.conf
            start_time=int(time.time())+7200
            epg_file=folder/"search-timer-fixture.epg"
            epg_file.write_text(f"C {channel} RTL Television\nE 12345 {start_time} 1800 50 FF\n"
                                "T Suite timer fixture\nD Native search timer test\ne\nc\n")
            assert svdrp("PUTE "+str(epg_file))==250
            core.timer_fixture={"kind":"epg","backendId":"default","channelId":channel,
                "eventId":"12345","title":"Suite timer fixture","channelName":"RTL",
                "matchedPerson":"Fixture Actor","matchedRole":"actor","personKey":"fixture actor\nactor",
                "startTime":str(start_time),"endTime":str(start_time+1800)}
            assert svdrp("LSTT ID")==550
            open_home()
            key("Up")
            for _ in range(11): key("Down")
            key("Ok");key("Ok");key("Red")
            start=cursor()
            key("Green");stage("fixture_timer_search_result",start)
            start=cursor()
            key("Ok");stage("fixture_timer_detail",start)
            key("Red");key("Back")
            assert svdrp("LSTT ID")==550,"cancelled timer was created"
            start=cursor()
            key("Red");key("Ok");stage("fixture_timer_created",start)
            code,rows=svdrp_reply("LSTT ID")
            assert code==250 and len(rows)==1 and channel in rows[0] and "Suite timer fixture" in rows[0],rows
            start=cursor()
            key("Red");key("Ok");stage("fixture_timer_duplicate",start)
            assert svdrp_reply("LSTT ID")== (code,rows)
            key("Back");key("Down");key("Ok");key("Red")
            start=cursor()
            key("Ok");stage("fixture_timer_stale",start)
            assert svdrp_reply("LSTT ID")== (code,rows)
            print("NATIVE_SEARCH_TIMER PASS cancel, create, duplicate, stale event, native LSTT readback",flush=True)
            # From the EPG event, select its actual projected person.
            # Both result domains must remain reachable without a new query.
            key("Back");key("Up")
            start=cursor()
            key("Ok");stage("fixture_timer_detail",start)
            start=cursor()
            key("Blue");stage("fixture_epg_cast",start)
            start=cursor()
            key("Ok");stage("fixture_named_recording",start)
            with core.lock:
                reads=tuple(core.requests[path] for path in ("/api/v1/search/recordings","/api/v1/search/epg"))
            start=cursor()
            key("Right");stage("fixture_timer_search_result",start)
            start=cursor()
            key("Ok");stage("fixture_timer_detail",start)
            start=cursor()
            key("Green");stage("fixture_named_recording",start)
            with core.lock:
                assert reads==tuple(core.requests[path] for path in ("/api/v1/search/recordings","/api/v1/search/epg"))
                assert core.requests["/api/v1/epg/preferred-artwork"]>0
            start=cursor()
            key("Back");stage("fixture_timer_detail",start)
            key("Back");key("Back")
            print("NATIVE_EPG_PERSON PASS EPG cast, both result tabs, detail switch and parent return",flush=True)
            # VDR, not SuiteHome, owns the following menu keys.
            # Verify the Suite skin output and actual VDR timer state.
            start=cursor()
            assert svdrp("HITK Timers")==250
            stage("fixture_native_timer_active",start)
            stage("fixture_native_timer_conflict_unavailable",start)
            start=cursor()
            assert svdrp("HITK Red")==250
            stage("fixture_native_timer_inactive",start)
            off_code,off_rows=svdrp_reply("LSTT ID")
            assert off_code==250 and len(off_rows)==1 and off_rows!=rows
            assert not (int(off_rows[0].split(" ",1)[1].split(":",1)[0])&1),off_rows
            start=cursor()
            assert svdrp("HITK Red")==250
            stage("fixture_native_timer_active",start)
            assert svdrp_reply("LSTT ID")== (code,rows)
            start=cursor()
            assert svdrp("HITK Ok")==250
            stage("fixture_native_timer_editor",start)
            start=cursor()
            assert svdrp("HITK Back")==250
            stage("fixture_native_timer_active",start)
            assert svdrp_reply("LSTT ID")== (code,rows)
            # Exercise the actual native confirmation dialog and VDR deletion.
            start=cursor()
            assert svdrp("HITK Yellow")==250
            stage("fixture_native_timer_delete_confirm",start)
            start=cursor()
            assert svdrp("HITK Back")==250
            stage("fixture_native_timer_active",start)
            assert svdrp_reply("LSTT ID")== (code,rows)
            start=cursor()
            assert svdrp("HITK Yellow")==250
            stage("fixture_native_timer_delete_confirm",start)
            assert svdrp("HITK Ok")==250
            deadline=time.monotonic()+5
            while svdrp("LSTT ID")!=550:
                assert time.monotonic()<deadline,"confirmed native timer was not deleted"
                time.sleep(0.05)
            print("NATIVE_TIMER_MENU PASS Suite columns, missing optional epgsearch, native toggle, editor, delete cancel/confirm and readback",flush=True)
            check_epg_schedule(channel,start_time)
            start=cursor()
            key("Down");key("Down")
            stage("fixture_home_next_hint",start)
            start=cursor()
            key("Ok");stage("fixture_home_next_detail",start)
            key("Back")
            start=cursor()
            key("Red");stage("fixture_home_timer_confirm",start)
            key("Back")
            assert svdrp("LSTT ID")==550,"cancelled Home timer was created"
            key("Back")
            start=cursor()
            key("Red");stage("fixture_home_timer_confirm",start)
            start=cursor()
            key("Ok");stage("fixture_timer_created",start)
            code,home_rows=svdrp_reply("LSTT ID")
            assert code==250 and len(home_rows)==1 and channel in home_rows[0] and "Suite timer fixture" in home_rows[0],home_rows
            key("Back")
            start=cursor()
            key("Up");stage("fixture_home_live_hint",start)
            start=cursor()
            key("Info");stage("fixture_home_now_detail",start)
            key("Back")
            start=cursor()
            key("Ok");stage("close_end",start)
            print("NATIVE_HOME_REMOTE PASS next OK details, direct Red cancel/create, native LSTT, now Info and direct OK Live-TV",flush=True)
            # Remove only the timer created in this isolated test instance.
            assert svdrp("DELT "+home_rows[0].split(" ",1)[0])==250
            assert svdrp("LSTT ID")==550
        if search_owner_fixture:
            check_conflict_owner()
    except Exception:
        # Preserve evidence in CI even if a non-gating scenario fails.
        with core.lock:
            print(f"NATIVE_DIAGNOSTIC_FAILED {mode} {args.size} requests={dict(core.requests)}",flush=True)
        raise
    finally:
        core.release.set();core.detail_artwork_release.set()
        core.close_streams()
        if process.poll() is None:
            process.terminate()
            try: process.wait(timeout=20)
            except subprocess.TimeoutExpired: process.kill();process.wait()
        reader.join(timeout=5)
        core.shutdown();core.server_close()
for mode in (("fast",) if args.epg_only or args.music_only or args.genre_only or args.screenshots else ("baseline","fast") if args.mode=="both" else (args.mode,)):
    measure(mode)
