# HOME.MEDIA – native Home-Erweiterung

Stand 10.12.2026, beauftragt. Keine Produkt- oder Hardwareabnahme.

## Geprüfte Referenzen

- SuiteOSD `8f5892dcf389b56ca710d96332073488d68b310f`: Root AGENTS.md, bestehende Home-Owner, `image-next-service-v1.h`, `photo_gallery.h`, `suiteosd.c` (Galeriepfad). Repository-Baum enthält keine weiteren AGENTS.md.
- Core `6ea58a8a60735864de0333297893e6947079eb40`: [Music mountHome](https://github.com/hotzenplotz5/vdr-suite/blob/6ea58a8a60735864de0333297893e6947079eb40/web/frontend/modules/music.js#L1640-L1874), [Image mountHome](https://github.com/hotzenplotz5/vdr-suite/blob/6ea58a8a60735864de0333297893e6947079eb40/web/frontend/modules/image-gallery.js#L466-L555), [Music orchestration](https://github.com/hotzenplotz5/vdr-suite/blob/6ea58a8a60735864de0333297893e6947079eb40/web/frontend/app.js#L47-L108), [Home order](https://github.com/hotzenplotz5/vdr-suite/blob/6ea58a8a60735864de0333297893e6947079eb40/web/frontend/index.html#L303-L304), [Music API](https://github.com/hotzenplotz5/vdr-suite/blob/6ea58a8a60735864de0333297893e6947079eb40/addons/music/API-v1.md), ImageGalleryApi.cpp and LocalImageGalleryProvider.cpp.
- mp3 master `4059a2666ed3fb987862bd28a109b779ab4c2185`: `music-service-catalog.h` (direct bounded native read, submit/take/cancel), `music-service-artwork.h` (native asynchronous PNG). Foreign repo unchanged.

## Existing web projections (ordered)

| Rail | Data / identity | Web action / native acceptance target |
| --- | --- | --- |
| Musik entdecken | albums sample=1, limit=9; exact opaque albumId, artworkTrackId separate; library shortcut | Open selected album or play selected album through mp3; shortcut preserves existing music entry |
| Musik nach Genre | genres, offset=0, limit=12; exact native genre title and count | Open matching genre; no synthetic genre artwork |
| Meine Favoriten | tracks, favorites=1, limit=12; trackId | Exact track selection/play |
| Meine Playlists | playlists, limit=12; playlistId | Exact playlist selection/play |
| Zuletzt gehört (lokal) | history limit=9; local actor/backend browser observations; trackId and exact albumId, at most 12 interleaved track/album cards (one album per distinct album identity) | Read actor-scoped history only if existing device contract admits it; exact native identity for playback, never claim native listening observation from shared snapshot |
| Bilder entdecken | Image Gallery library sample=1; max 9 distinct sourceId/relativePath pairs + gallery shortcut | Open selected picture in existing gallery or existing native player only with proven local identity |

No separate recently added albums, artist, recommendations, photo albums or favorite photos Home rail is defined in these web owners. Music uses square covers and native track artwork IDs; genres/playlists can have icon fallback. Image cards are 4:3, use existing preview route, and the web sample is once per visit. Music is deferred until near viewport, serialized per backend, with sample retained by revision and coalesced SSE catalog hints; image sample has no timer. Web order music 90 then image 100.

## Contracts and boundaries

Music API development read routes: GET /api/v1/addons/music/{capabilities,playback,albums,genres,tracks,playlists,history,artwork}, backendId required, existing recordings.view admission per documented contract. Mutation /play uses remote.control and Browser CSRF; do not assume device POST admission or use it for remote playback. Device music SSE domain is documented. Confirm actual router admission and selected backend/local VDR identity before using data. Native mp3 direct catalog/artwork contracts are present; exact native playback/genre handoff, ABI and local identity must be verified before wiring. Native provider busy is not empty success. No browser audio port and no new grants.

Image web library sample uses Core sourceId strings and relative paths; the existing native ImageNext-Browse/Thumbnail/Play-v1.0 uses integer source indexes and relative paths. Its Browse enumerates sources or a requested directory; no random-sample method or stable Core-source-ID mapping is present in the inspected shared header. Do not equate ids by index/title, enumerate the filesystem directly or silently substitute a different sample as web parity. Prove an existing mapping or document the exact owner-side gap. Retain the local native gallery, its bounded asynchronous ARGB thumbnail cache and path checks.

## Acceptance / implementation ownership

NativeHomeCache and existing bounded queues own Home readback; use visible/focused prioritization, preserve valid content while refreshing, profile/backend isolation, existing denial/invalidation semantics and no additional permanent polling. No synchronous HTTP, filesystem enumeration or decode in drawing. Use media-specific geometry with existing navigation, stable IDs and viewport/focus readback. Missing optional sources must not prevent existing Home or sidebar navigation.

Fixtures: realistic identities, duplicates, empty/disabled/unavailable/denied, missing artwork, targeted invalidation, focus and scroll, exact local play/open, return path. Verify native menu lifecycle, VDR 2.8.3/2.8.4 matrix, package and real TV separately. Existing recording rails and frozen ZAP.5 reference must remain unchanged; pause and recording-priority validation remain separate. Kodi/Plex comparison not yet verified. No tests run for this documentation slice. Product integration, router/identity closure and real acceptance remain open.

## Native music contract slice

The existing Core HTTP gate (`core/security/include/SecurityHttpGate.h`, lines 2057–2124 at the pinned Core commit) admits authenticated Music/Image read requests with one valid backendId and recordings.view. Local native mp3 reads need no Core session; never reuse an unrelated backend's IDs. Exact native playback is available for album alias/title/artist, track ID and playlist ID via MP3-CatalogPlay-v1; there is no genre-specific playback operation in that service. The new `music_home.h` isolates bounded native query construction, lossless action identity, duplicate filtering and play request construction. The test target is included in the existing navigation CI job. This is a contract foundation, not a rendered or dispatch-connected Home rail. CI, integration and real playback remain unverified.

## Native runtime slice on main (11.12.2026)

Four local mp3 catalog rails are wired into the existing HomeRead queue, Home collection paging, focus and square cards. Album discovery includes the library shortcut; genre selection queries native tracks with the exact genre. Native track/album/playlist playback uses MP3-CatalogPlay-v1 on the main thread. Direct catalog and artwork readbacks run on the existing worker budget; native MP3 library/scan events invalidate local music reads. No Core login or second catalog for native music. Missing covers have a local glyph. Build/CI and actual VDR/TV handoff still require evidence. Personal browser history and Image discovery are not implemented by this slice.

Native runtime follow-up: compare the MP3 snapshot's library revision, not every scan-start event; retain valid visible data while refresh is pending; report a failed native play result only for the request admitted by this OSD. Native integration fixture and TV evidence still pending.

Added separate `--music-only` native VDR fixture scenario (not physical audio playback) for exact album alias, genre track, favorite and playlist dispatch. CI evidence pending.

## Native photo discovery

The local TV projection uses only the configured image_next source list and its existing Browse/Thumbnail/Play ABI (owner `920af810e93025d51812b5968f0a336087abba19`). A bounded breadth-first reservoir sample follows the Web algorithm over native source indices and relative paths, with no Core source-ID/index assumption. This is equivalent local discovery, not the same remote Core image inventory; the rail explicitly says Lokal. The provider performs the original directory listing and path checks; a complete native folder listing may exceed the projection's per-folder entry budget. The existing bulk read worker keeps it off the OSD thread. Up to nine unique photos plus gallery shortcut, 4:3 image area, native thumbnail cache, exact native fullscreen play. Missing source/thumbnail errors retain the ordinary sidebar path. No new service ABI. Fixture and CI acceptance pending.

## Personal music history

The fifth Music rail projects the paired actor's existing local-listening history from Core, ordered as in Web (track then unique album, maximum 12 cards from nine tracks). Covers are fetched with the existing Device-authorized artwork route and isolated from native catalog pixels. Music SSE and account/profile invalidation discard old personal projections. No local playback history is invented from the native player's snapshot. Selection uses an asynchronous fresh history read and the exact native source match from Core commit 8fc9d6b1b2714307224bf0359ddbf75886cf36df; the local MP3 source row must match before main-thread play. Album selection additionally verifies the opaque album identity. Older Core versions can display history but cannot confirm the optional native action. This is catalog identity matching, not a host/content fingerprint. Both final rails are wired; physical TV and current CI acceptance remain pending.

## Shared genre artwork correction (11.12.2026)

Home uses the individual Core film and music SVGs in the existing installed
`channel-logos/vdr-suite-brand` directory, with canonical film IDs and
presentation-only music tag aliases. The existing poster worker, focus,
geometry and navigation are retained. The generic SVG is the unknown-genre
fallback; missing assets degrade to the existing matte. Native decoding,
build, package and physical TV acceptance are not yet verified. This change
does not establish a fix for missing native album covers.

The existing native artwork CI job checks every individual vector asset from
immutable Core `a9564dba02c57c8ac36b409f0c4db67fbca27ff2` through the real librsvg decoder and installed-brand
root layout; fixture and physical TV evidence remain distinct. The code
candidate is SuiteOSD `bf7d20718c7e20e95b7b65bb2837d4488e92bebf`; the test/workflow-only follow-up does not
change plugin build inputs or require a new operator package build.

## Installed PNG failure and shared worker correction (11.12.2026)

The operator log for 0.9.53-dev confirms nonempty native artwork reaches the
OSD decoder but is rejected; the bridge also returns existing 512px PNGs.
Use linked libpng for both file and memory PNGs, preserving the original
owner/cache. The exact host cause of the old loader failure is not established.
Schedule only one local genre job at a time in the existing worker set so
recording work can progress; missing SVGs are not successful matte images.
No new art, requests, caches or geometry. Physical TV and latency comparison
remain separate from automated PNG and SVG checks.

## Visible genre delivery follow-up (11.12.2026)

The operator confirmed the album PNG fix on real TV, but both genre rails still
lack artwork. One local-only visible genre batch now runs independently of the
network poster slots in the existing dispatcher, with the same LRU and original
Core SVGs. Artwork identity is the motif, not a catalog tag: e.g. Dance Hall and
Dancehall share pixels while preserving their separate card/action identities.
No database/HTTP requests are added. The exact target-host SVG failure is not yet
established; native runtime composition and physical TV acceptance remain distinct.

## Public genre asset access (11.12.2026)

Real yaVDR: both legacy parent directories were root:root 0700, eight reads
as vdr failed EACCES; the unchanged native decoder passed all 57 original
individual SVGs as root. A temporary readable sibling path and symlink into
the existing channel-logo search roots verified 7/7 film and music genre
artworks on their first stable frames without a VDR restart (PID 334264).
The durable fix belongs to Core packaging: install immutable assets under
`/usr/share/vdr-suite/channel-logos/vdr-suite-brand` and repair only the
three package-owned public directory modes to 0755. SuiteOSD retains its
existing root lookup and requires no new API, cache or directory. The
separate sibling-root candidate is superseded. The canonical host path
repair and physical TV presentation remain to be verified separately.

## PERF.1 Core phase correlation (11.12.2026)

The existing opt-in HOME_HTTP trace additionally consumes numeric Core
`core-receive`, `core-handler`, `history-lease`, `history-cache`,
`history-binding`, `history-project` and `history-admission` timings.
Old servers report -1 (unknown); no new requests, credentials, raw URLs,
workers or persistent polling. Core receive starts at accept and excludes
kernel backlog; history admission is a subset of projection, while artwork
read is a subset of handler. Do not double-count these durations. Real host
comparison pending. Canonical genre assets passed 58/58 VDR reads and 7/7
film/music slots at the first stable frame after removing the temporary link;
VDR PID 334264 unchanged; physical TV presentation not observed.

## PERF – real Home regression correction (13.12.2026)

Operator reports slower Home and missing artwork. Existing real SVDRP trace on VDR PID 558357 / Core Fix 7 shows quick navigation with Recommendations 2/7, Movies 5/7, Series 1/7, Music albums 1/6 on individual first visits; these rails are complete on return. Local genre assets 7/7. A native music artwork unavailable event was logged; exact owner error is not proven. Quick-run 34 keys, 351 flushes (5.055 s cumulative), 59 HTTP calls; recording artwork median 83.656 ms / max 277.389 ms, series rail 500.326 ms. No matched pre-PERF trace in this report; no quantitative regression claim. 0.9.63-dev corrects stale native queue priority, successful rail completion racing cancellation, premature optional poster lookahead while visible recording data is pending, and a bounded retry for transient native album cover failures. Existing four poster slots, two rail lanes, native owner and authorization remain; no new services or polling. Actual VDR build/CI/physical TV and comparative cold/warm performance still NOT_VERIFIED. Flush cost requires separate measured analysis; no unproven animation or ZapCache change.

0.9.64-dev follow-up: vertical repeat keys skip animation; an interrupted vertical strip is removed without rendering its obsolete destination, then the current key draws its new destination once including consumed worker completions. Preserve single settled scroll animation and all horizontal hero/ZapCache behavior. Existing recording-card selection remains unchanged, and valid native pixels retain their successful status when a refresh fails. Native pixel/keypress and physical TV comparison pending.

0.9.65-dev source follow-up: the personal music-history completion previously replaced an existing decoded cover even on transient HTTP failure. Reuse the existing recording-poster transient classification and one-retry budget; preserve already displayed pixels only within the unchanged history scope generation, keep fresh visible demand ahead of retries, and retain replacement/removal on denial, definitive failure or new scope. No new worker, polling or authorization change. Regression assertions cover retained pixels, bounded retry, denial, missing image and changed scope. This is a source defect correction, not evidence that the earlier first-visit delays were caused by personal history. Native build, CI and physical-TV comparison pending.

0.9.66-dev follow-up to the installed 0.9.65-dev host trace: cold scroll showed New recordings 0/7, Movies and Series 7/7, Music albums 6/6; return completed the populated rails. The trace contained a 1.720 s card worker, a separate 17.198 s recorded result readback gap and 1.187 s Core vdr_poll stall; these are not proven to share a cause. The native New fallback previously launched an individual canonical search while the authoritative rail was pending. Keep the native titles and cached pixels, but defer new fallback searches until that rail settles unsuccessfully; unauthenticated/native projections and the recording browser retain their existing path. Include the existing card future in the dashboard fast-response predicate so a pending fallback read is not omitted. No new worker, polling or authorization changes. Native host and physical TV validation pending.

0.9.67-dev: physical TV reported much faster with Core Fix 9, but occasional fast-navigation pauses remain. Host journal at 20:38:23–24 showed two VAAPIVideo atomic commit failures (ENOSPC) and a 1321 ms video queue refill after leaving the hero preview. Separate from that transition, sidebar moves at 20:38:51 issued four fullscreen/preview pairs within 71 ms. Negotiate the next preview slot first; on the same device apply it directly instead of restoring fullscreen before each move. Invalid slots, real replay, leaving preview and changing devices retain restoration. No change to ZapCache, vertical animation, renderer, or Core. Exact causation of the reported freeze and physical TV acceptance remain open.

### PERF-FINAL.1 Fix 14 · 0.9.68-dev · 14 December 2026

With Core 0314d31 and SuiteOSD 3f91b5a the 120 s manual run covered 96
views and 72 HTTP calls (46 artwork, maximum 350.9 ms). Open took 52.8 ms.
No Core stalls appeared in the supplied excerpt. Series job 117 spent
0.5 ms queued and 814.5 ms working. Series scans all 100-item pages before
publication. Web can report partial progress and coalesce the scan.
Dispatch 117 started offscreen. Five of six genre requests belonged to
Series, all HTTP 200 (796.875 ms total, 404.734 ms inside handlers).
The UI took the result at +827.75 ms, before the first observed stable
Series frame (+871.01 ms, 1/7 posters), then 7/7 at +1205.91 ms.
This healthy run cannot establish post-film stability or physical paint time.

Under Fix 12, 01:10:27 Continue and 01:10:54 Recent spent 2291 and
3901 ms in the cache status SQLite path with zero measured repository
mutex wait and 2/1 microseconds of scope lease wait. Both returned 200.
The first menu closed at 01:11:31 before refresh started at 01:11:33.
The next opening saw four cache_not_ready responses. GetScraperVideo
held the VDR main thread for 5146 ms at 01:12:56. A further 3956 ms
handler ended at 01:13:00. Under Fix 13 at 07:40:29 a separate Agent
heartbeat took 3240 ms. No evidence ties it to a concurrent Home outage.

An initial transient failure used to leave attempted set until invalidation.
The existing visible pass now retries after 250 ms and then 1 s at most,
including prerequisites for recommendations and random folders. No retry
for denied access, invalid data or authoritative empty responses. Existing
request IDs, cancellation and scoped invalidations still own admission.
Test with a single injected Series 503 and verify recovery without another
key. Real post-film acceptance, scraper stalls and SQLite phases remain open.


[Run 471](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/49231499285)
at 18f8ca9: 14/14 jobs passed. The VDR 2.8.4 diagnostic explicitly
reported three NATIVE_SERIES_RETRY and NATIVE_SERIES_NAV passes.
Run 470 stopped before these checks because a rapid key superseded the
animation awaited by the fixture. The test now measures a settled scroll.


### PERF – closed Home native scraper scheduling (0.9.69-dev, 14.12.2026)

The Fix 12 trace documented a 5146 ms GetScraperVideo main-thread call.
NativeHomeCache::closed previously demoted pending requests without removing
them; native snapshot changes also enqueued fresh programme artwork with
Home closed. Keep the existing thread/lock contract and discard pending
programme/focus/timeline work on close. Closed native priming prepares
channel logos only (asynchronous file/decode); completed cached pixels,
in-flight decode completion, snapshots, graphics and authorized public
artwork priming remain intact. Reopening schedules native artwork on demand.
Cold native EPG posters may appear later; compare actual cold/warm opening,
navigation and closed-TV stalls. This removes new closed-Home native
GetScraperVideo dispatches, not all VDR/TVScraper service calls. No API,
thread ownership, authorization or persistent-cache change. Queue policy
regression assertions added to the existing artwork test; build, CI,
physical TV and package acceptance remain NOT_VERIFIED.

### PERF – closed Home cold-start dispatch (0.9.71-dev, 19.12.2026)

The 19 December host trace (closed Home, run=0) shows 15 native preparation
workers taking about 107 ms in total, but spending about 12.8 s combined
between worker return and result readback. This is not a measurement of
visible rail completion. Reuse the single native artwork worker to prepare
up to 16 queued logos per idle dispatch; consume all results on the VDR
thread using the existing generation and cache rules. No closed-Home native
scraper dispatch is reintroduced. Visible programme and focus work remains
single-item, and requests for in-flight logos are deduplicated. Start the
existing independently cancellable public artwork prime without waiting for
logo completion; its profile, manifest and cacheability rules are unchanged.
The faster Webfrontend is a reference, not proof of cacheability for paired
OSD devices. No new persistent cache, HTTP route, polling or worker slot.
Compare the native_logo_batch_submit trace and actual visible cold/warm
rail completion on the real host; hardware results remain NOT_VERIFIED.
