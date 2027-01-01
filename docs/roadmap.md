# Suite-OSD – Roadmap

## MLD.6 – native SuiteOSD-Paketierung (13.12.2026)

[MLD-6.6-Rezeptkandidat und Abnahme mit Pit](../packaging/mld66/README.md): gepinnter 0.9.62-dev-Quellstand `e8f35ef`, GPL-Lizenzinventar, Cross-Build und dynamischer VDR-API-Suffix; keine zusätzlichen Dienste oder Architektur-Ausschlüsse. Externer MLD-Layer, dessen genaue Paket-ABI-Kopplung, echter BitBake-Build und Hardware-Abnahme bleiben offen. Unabhängig vom Media-Import.

## HOME.MEDIA – native Music- und Image-Home-Rails (10.12.2026)

Neue ausdrückliche Maintainer-Entscheidung: die Home-Rail-Ausnahme vom 07.12.2026 wird revidiert. Die beiden nativen Sidebar-Einstiege, Galerie, bestehende Rails und freigegebene Live-/ZapCache-/Replay-/EPG-Pfade bleiben unverändert. Abschnitt 5 der AGENTS.md enthält noch den historischen Ausschluss; AGENTS.md bleibt auf ausdrücklichen Auftrag unverändert. Für diese konkrete Erweiterung gilt die neuere Maintainer-Entscheidung, nicht eine allgemeine API- oder Scope-Erweiterung.

[Owner-/Vertragsanalyse und Abnahmematrix](home-media-integration.md). Referenz Core main `6ea58a8a60735864de0333297893e6947079eb40`, SuiteOSD-Ausgangsstand `8f5892dcf389b56ca710d96332073488d68b310f`.

| Arbeitspaket | Umfang / Abschluss |
| --- | --- |
| HOME.MEDIA.0 | Ist-Rails, native Owner, tatsächliche Geräteverträge und lokale Identität nachweisen; Teilanalyse dokumentiert, Vertragslücken offen. |
| HOME.MEDIA.1 | Vier native Music-Katalog-Rails in bestehender Lesequeue und MP3-Ereignissen angebunden; CI/Integration noch offen, persönliche Historie offen. |
| HOME.MEDIA.2 | Vier quadratische Music-Rails, Genre-Titelprojektion und native Wiedergabeaufträge angebunden; Rückkehr-/TV-Abnahme offen. |
| HOME.MEDIA.3 | Lokaler image_next-Sample über bestehende Browse-ABI; keine Core-ID/Index-Gleichsetzung. Quellen und native Pfade bleiben beim Owner. CI/TV offen. |
| HOME.MEDIA.4 | Lokale 4:3-Bilder-Rail, vorhandener Galerieeinstieg und exakter nativer Play-Service angebunden; CI/TV offen. |
| HOME.MEDIA.5 | Bestehende NativeHomeCache-/Worker-/SSE-/Artwork-Architektur, sichtbare Karten zuerst; keine zyklischen neuen Abfragen. |
| HOME.MEDIA.6 | UNIT/CONTRACT, native Integration, BUILD 2.8.3/2.8.4, CI, PACKAGE und REAL-VDR/TV getrennt nachweisen; Referenz ZAP.5 unverändert. |

Stand: beauftragt, keine Produktimplementierung oder neue Abnahme durch diesen Dokumentationsstand. Keine zusätzliche Freigabestufe innerhalb des beauftragten Umfangs.

## ZAP.5 – Regressionen am eingefrorenen Referenzstand

[Abnahmematrix und Hardware-Nachweise](zap-regression.md). Produktstand 0.9.50-dev bleibt unverändert. Native Regression für überholte Frame-Generationen bei aufeinanderfolgenden Kanalwechseln ergänzt; CI [48633602267](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48633602267) am Testcommit faae263: 14/14 erfolgreich, einschließlich NATIVE_HERO_SUPERSEDED_FRAME PASS. Automatisierter realer VDR-Test 17 PASS / 0 FAIL / 1 NOT_VERIFIED: Live/EPG/Vollbild bestanden, Replay-Auswahl zunächst übersprungen. Ergänzender realer Replay-Test 10.12.2026 21:11 CET: H.264/AAC-PCM-Aufnahme gestartet, Stop, Live-Hero 20 → 21, Rückkehr zu Kanal 20, Vollbild und unveränderter VDR-PID 235132 PASS. Pause NOT_VERIFIED (ALSA RUNNING allein nicht ausreichend); Resume-Readback bestätigt laufende Wiedergabe, nicht die vorangegangene Pause. Ein behobener ALSA-Underrun und HTTP 503 der Replay-Historie separat ohne nachgewiesene ZapCache-Kausalität. Reale Aufnahmepriorität bei Tunerknappheit und eindeutige Pause weiterhin offen. Keine Neuinstallation erforderlich.

## ZAP.4 – Fresh-frame gate (0.9.50-dev)

User's real-TV feedback on 0.9.49-dev: brief held picture during extremely fast zapping. VAAPIVideo intentionally retains its scanout framebuffer across BeginStreamSwitch; VDR channel-number readback alone cannot identify the new picture. Optional read-only `VaapiVideo-FrameState-v1.0` from the VAAPIVideo fork reports generation and fresh non-synthetic accepted visible video commit. SuiteOSD keeps the existing opaque logo in the hero slot until the generation differs from the pre-switch readback and has a fresh commit. No fixed extra delay, video-plane change, black frame, audio change or decoder flush. Fast native idle dispatch bounded to two seconds; afterward ordinary idle readback continues without revealing an unproven picture. Missing service before switching retains existing behavior. A newer switch replaces the gate; external channel change invalidates it. Fullscreen OK, EPG, rails and history remain unchanged. Continuous-motion and audio-prime delays remain separate; this is not physical TV scanout evidence. UNIT/BUILD/CI/PACKAGE passed for this candidate; CI [48627357047](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48627357047), 14/14 jobs successful. REAL-VDR installation and subjective rapid-zap TV acceptance passed on 10.12.2026 (SuiteOSD 8721db0253d4a5f1e7dc8e3fec3c79259a6bedcd, VAAPIVideo 79e24f58c0e3ca455789f9b57adbeb93f96810d5, ZapCache 0.4.0, VDR 2.8.4 / ABI 14). User reports "ES IST PERFEKT!" after installing both packages; no further visual issue reported. Joint rollback retained. No new measured optical latency, buffer-hit statistics or complete replay/timer regression evidence from this acceptance. Freeze this working pair as the reference for further work. ZAP.4 fresh-frame gate accepted; directional prefetch optimization remains separate and open. ZAP.5 regression and ZAP.6 upstream review remain open.

## OSD.16 / ZAP.3 – native bewegte Live-TV-Vorschau (0.9.49-dev)

Basis: VAAPIVideo-Hardwarevergleich [61090b3](https://github.com/hotzenplotz5/vdr-plugin-vaapivideo/commit/61090b3a9de5dbb6d7e336ea03a559bdf5d2cb0e): 69,9 ms mittlerer erster DRM-Commit bei sieben Puffertreffern, 171,3 ms über alle acht Wechsel. Das ist keine Messung der gesamten OSD- oder TV-Latenz.

Akzeptanz: Links/Rechts im sichtbaren Live-Hero, zirkuläre native Kanalliste, letzte Auswahl nach 220 ms Ruhe und Ende der vorhandenen Animation; echter VDR-Kanalwechsel mit offenem OSD, unveränderte Video-Geometrie, OK ins Vollbild; keine verspätete Aktion bei Kontextwechsel, geänderter Auswahl oder externem Kanalwechsel. Ohne skalierbare Vorschau oder bei deaktivierter LivePreview bleibt die bisherige Auswahl/OK-Funktion erhalten. Native VDR-Gerätewahl mit LIVEPRIORITY und Query vor automatischem Wechsel; keine eigene Receiver- oder Aufnahmepriorität, kein erzwungener Wechsel bei fehlendem Gerät. Fehler als Hinweis, explizites OK bleibt verfügbar. ZapCache bleibt optionale Beschleunigung, EPG-Fokus bleibt reine Vorauswahl. Keine neue API, Sortierung, IDs, Grants, History-Mutation oder Cover-Logik. Kodi/Plex-Vergleich nicht erneut verifiziert.

Der Mainthread führt genau eine aktuelle native Aktion aus; keine Sleeps, keine Switch-Worker, keine zusätzliche Wiedergabe. Die Videoöffnung folgt dem tatsächlichen VDR-Kanal-Readback statt dem verzögerten Snapshot. Erster physischer Frame, alte Scanout-Pixel im Ausgabeprovider, kontinuierliche Bewegung, Ton und Geometrie beim Wechsel müssen am TV geprüft werden. UNIT/BUILD/CI/PACKAGE/REAL-VDR noch separat nachzuweisen. ZAP.4–6 und native Statistik-Callbacks bleiben offen.

### REAL-VDR/TV: erste erfolgreiche Karussellprobe, 10.12.2026

Installierter SuiteOSD-Kandidat 0.9.49-dev, Commit cbb869b045572f59703b433cba01468ce3a0ded0, VDR 2.8.4 / ABI 14, yaVDR Resolute, Intel i915/iHD, zwei DVB-C-Tuner, VAAPIVideo mit nativem ZapCache-Patch. Paketprüfung und Installation erfolgreich laut Nutzerprotokoll. Nutzer bestätigt die Live-Karussell-Funktion ausdrücklich positiv; bei sehr schnellen Wechseln bleibt das letzte Bild kurz stehen. Keine optische Latenzmessung und keine gesonderte Bestätigung sämtlicher OK-/Back-/Audio-/Replay-/Timer-Regressionsfälle.

Journal 20:12:30–20:12:50: elf erfolgreiche native Hero-Kanalwechsel (5,6,5,4,5,6,7,8,9,10,9). ZapCache STAT: 11 Wechsel, vier gepuffert (36,4 %), null mit synchron gepuffertem Audio, mittlerer Splice-Rückstand 500 ms (640/600/220/540 ms). Ein expliziter fehlender I-Frame für Kanal 4. Neun protokollierte langsame native Switch-Aufrufe zwischen 56,383 und 171,502 ms; zwei weitere erfolgreiche Aufrufe ohne entsprechende Slow-Meldung. Das sind keine Key-to-screen-Zeiten. Nur ein ScaleVideo-Filter-Rebuild im vorliegenden Ausschnitt (286,154 478x268), kein Nachweis jeder einzelnen Frame-Geometrie. Kein Absturz im Ausschnitt.

ZAP.3: grundlegende native Karussellfunktion auf realem Gerät bestätigt. ZAP.4: kurze sichtbare Standbildphase bei sehr schnellem Wechsel zunächst mit Streamgeneration/erster neuer Frame-Ausgabe und Audio-/Pufferbereitschaft korrelieren; nicht blind zusätzliche Sleeps, Schwarzbilder, Decoder-Flushes oder globale ClearOnChannelSwitch-Konfigurationsänderungen einführen. Bereits gemessene schnelle Ausgabe und flüssige OSD-Navigation erhalten. Ob das beobachtete Bild aus dem vorherigen Kanal stammt oder das erste neue Bild kurz stehen bleibt, ist noch nicht nachgewiesen. ZAP.5/6 bleiben offen. Keine Produktänderung in diesem Nachweiscommit.

## OSD.16 – Home-Artwork vor optionalem Titel-Readback (10.12.2026)

0.9.43-dev: bekannte exakte Artwork-ID und privater Bildcache werden unmittelbar über den vorhandenen Geräte-/Artwork-Vertrag verwendet. Fehlende kanonische Titel werden als nachgelagerter eigener Abschluss über denselben begrenzten Worker-Pool aufgelöst, höchstens ein optionaler Metadatenauftrag gleichzeitig; sichtbare Bilder vor angrenzender Prefetch-Arbeit. Ein Versuch je Projektion/Revision, bestehendes SSE-Readback, gültige Pixel bei temporären Fehlern und explizite 401/403-Entfernung erhalten. Keine Änderung an History/Replay, IDs, Pairing, API oder Worker-Anzahl. Native Fixture prüft exakte Artwork-Anfrage vor optionalem Detail und die bestehende Titel-Recovery nach 503/SSE. BUILD/CI/REAL-VDR und Zeitvergleich für 0.9.43-dev noch NOT_VERIFIED.

[CI #415](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48567096885), 000fdca55603721eb2d9480c65c46d214bfb92e7, 0.9.42-dev: 14/14 Jobs, native Scraper-Episoden-Ausgabeparameter in drei Auflösungen PASS, 78 native PNGs samt SHA256/Abmessungen/Commit geprüft; sechs Poster und freie rechte Fläche im Originalbild bestätigt. Resolute 2.8.4 Paket/Load ABI 14 PASS; tatsächliche DEB-SHA256 93b416c639919d74310220a114e112895d297421d6737949020523b6a25fac1d. Reale TV-Wirksamkeit noch NOT_VERIFIED. HTTP 503 bei 239 us Connect und 1118582 us TTFB ist kein nachgewiesener Verbindungsfehler; separate Ursache im Core noch offen.

## OSD.16 – TVScraper-Absturz auf yaVDR (10.12.2026)

REAL-VDR: Nutzer-Stacktrace PID 187659, 15:07:18 CET, 0.9.41-dev, VDR 2.8.4/ABI 14, TVScraper-Paket 1.2.16+git20261113-10-50d0867: MainThreadHook -> SuiteOSD -> cScraperVideoImp::getEpisode -> SIGSEGV bei 0x8. `ReadScraperDetail` übergab name=nullptr. Im öffentlich verfügbaren historischen TVScraper-GitHub-Stand `2e63f40aff747f6dd8786aa8c2c7a4ef65cd5f08` schreibt getEpisode bei fehlenden lokalisierten Namenszeilen ungeschützt über name; exakter installierter Codeberg-Commit konnte noch nicht eingesehen werden. 0.9.42-dev stellt für alle acht Ausgaben gültigen Speicher bereit, erhält vorhandene Titel sowie Overview-/Laufzeit-Fallback. Keine Deaktivierung von TVScraper oder Änderung an Replay/History, Locks, API oder anderen Plugins. Native Fixture ruft dieselbe ReadScraperDetail-Funktion mit fehlenden Namensdaten und fehlenden Episodendaten auf. CI/Paket/REAL-VDR-Abnahme des Fixes ausstehend. Separater RestfulAPI/libcxxtools-Absturz 14:19:33 und langsames Core-Artwork nicht durch diesen Fix erklärt.


## OSD.14/16/17 – Integrations- und Titelkorrektur (10.12.2026)

[CI #407](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48549340706), `754f748`: bisherige nicht blockierende Replay-Mark- und EPG-only-Fehler behoben. Tatsächlicher VDR-Default-OSD-Owner wird vor Replay-Probe freigegeben; EPG-only wartet auf die gezeichnete native Sendung statt auf einen durch Refresh-Notice ersetzten Footer. Unveränderte Pixel-Assertions und Home-Timing-Barriere. Protokoll bestätigt native Schnittmarken/Entfernung, Timeranlage/Abbruch/LSTT/externes DELT, tatsächlichen VDR-Editor mit Speichern/Abbruch/Rückkehr, Senderprogramm und epgsearch-Handoff mit simulierter Owner-Fixture.

[CI #409](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48549714876), `a43e869`: 14/14 reguläre Jobs, Replay- und EPG-only-Diagnosen bestanden. [72 native PNGs](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48549714876/artifacts/16406893427), 24 je HD/FHD/4K, Hashes/Dimensionen/Commit geprüft. Tatsächliche Auswahl ARD und ZDF, Vorschau und gefilterte horizontale Zeitleiste mit genau zwei Sendern visuell in allen drei Größen bestätigt, laufender Kanal unverändert.

0.9.41-dev: [7706de3](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/7706de347f339a654e0a6d3e4048076d0be85c7d) repariert die Aktualisierung des erfolgreichen Detailstatus im Home-Poster-Cache und gibt kanonischem Kompakttitel in Karte und Fokus Vorrang. Keine neue HTTP-Route, kein zusätzlicher Abruf, keine Änderung der Identität, Dateinamen oder History-/Replay-Lifecycle. [6ac28e6](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/6ac28e6318688d6b144916f9851720ec8dec3de5) testet konkret DE - Papillon (1973) mit vorhandenem Artwork und temporärem Detailfehler/SSE-Recovery sowie DE - Rom (2005) (US) mit kanonischen Kompaktmetadaten ohne redundanten Detailrequest. Der neue Test- und Paketnachweis steht bei diesem Eintrag noch aus; reale TV-Optik und History-End-to-End bleiben separat NOT_VERIFIED. Kein Merge nach main.


## OSD.14/16/17 – Native EPG-/Designabnahme (10.12.2026)

Entwicklungsbranch `work/osd-epg-redesign`, 0.9.40-dev. Produktstand [2ca9cc2](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/2ca9cc2fcdd83c54f3c9121e7e8a3e062b9153f2), [CI #402](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48542015861): 14/14 reguläre Jobs erfolgreich; beide Resolute-Pakete vorhanden. [Native PNGs](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48542015861/artifacts/16404018146): 22 Aufnahmen je HD/FHD/4K, alle 66 Manifest-Hashes, Abmessungen und Commit-Zuordnung geprüft. Horizontale EPG-Zeitachse: getrennte Uhrzeit-/Jetzt-Zeilen, sieben Senderzeilen sichtbar. Die PNGs zeigen echte native OSD-Pixel aus synthetischen Testdaten, keine echte TV-/Artwork-Abnahme. Der Gruppen-Screenshot mit Rückkehr per Back belegt keine geänderte Gruppenfilterung.

PACKAGE/INSTALL und REAL-VDR: Nutzerprotokoll vom 10.12.2026 belegt lokalen Paketbau, zwölf Testgruppen, Upgrade 0.9.38 auf 0.9.40-dev, aktiven yaVDR 2.8.4/ABI 14 sowie erfolgreichen `PLUG suiteosd SNAP` (SVDRP 250, PNG im Zielverzeichnis). Exakter installierter Git-Commit aus der Versionsausgabe nicht ableitbar. Reale TV-Optik, kanonische Papillon-/Rom-Titel und vollständige History-Regressionsabnahme separat offen.

PRODUCTION-INTEGRATION: optionale native Diagnostik in CI #402 trotz grünem Gesamtstatus nicht vollständig bestanden: Replay-Schnittmarken-Pixel und unabhängiger EPG-Start (Home-Artwork-Timeout). [af450889](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/af450889f75ca8ca04bf66f2856b2fd45b0ffe6c) ergänzt Ist-/Soll-Pixel, Geometrie und Aktivierung ohne Änderung des Assertionsvertrags; [0a31566](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/0a31566e225fe708113743cbc62ea501f266ce99) trennt im EPG-only-Test die native Navigationsbereitschaft nach explizitem Refresh vom unveränderten vollständigen Home-Timing-Barrier. Neue CI-Nachweise stehen bei diesem Eintrag aus. History, Playback und produktive API-/Owner-Verträge in beiden Testcommits unverändert. Kein Merge nach main.


OSD.16 ZapCache (0.9.36-dev): optionale native Auswahlmeldung im Live-TV-Hero und den sechs EPG-Ansichten über ZapCache-Select-v1.0; 0 beim Verlassen, kein Umschalten beim Fokus. ZapCache-Channels-v1.0 liefert gerätebezogenen Status (vorgetunt / Puffer bereit), nicht die Garantie gepufferter Wiedergabe. VDR bleibt Owner des OK-Senderwechsels; ZapCache priorisiert echte Aufnahmen und übernimmt Debounce und Tunerwahl. Ohne Service unveränderte Bedienung. Upstream 0.4.0 d0cc5c4, MIT-Serviceheader dokumentiert unter vendor/zapcache; keine Änderung an VAAPIVideo, keine neue API oder Paketpflicht. Akzeptanz: Fokuswechsel, keine Wiederholung identischer Auswahl, readback nur für fokussierten angeschlossenen Receiver, Freigabe und fehlender Service; echte Umschaltzeit und TV-Abnahme offen. Zweite Live-Vorschau und Splice-Ausgabe bleiben getrennt. Kodi/Plex-Vergleich nicht erneut verifiziert.

OSD.16 Home v2 (09.12.2026): größere Karten, separater Postertext, kompakter Fokuskontext ohne feste rechte Spalte; Native-Logo-Fallback bei Snapshot-Aktualisierung erhalten. Siehe Designvertrag. Build, CI und TV-Abnahme gesondert nachweisen.

OSD.16 TV-Feedback nach Home v2 (09.12.2026): Überschriften vor opaken Rahmen schützen, Abstände/Sidebar verkleinern, echten VDR-Mute-Zustand zeigen. Live-Vorschau eines anderen Senders und schnelles Umschalten benötigen nachgewiesene Tuner-/Ausgabe-Integration; kein eigener Player. Leere Historien-Rails: nativen Replay-Baseline-/Bridge-/POST-Pfad mit datensparsamen Statusmeldungen diagnostizieren, tatsächlichen Host-Fehler und SSE-Readback nachweisen. Keine Historien-Fallback-Daten erfinden.

Stand: 2026-12-08 · Verbindliche Konsolidierung des Maintainers · Repository `hotzenplotz5/vdr-plugin-suiteosd`, `main`.

## Aktuelle Produktgrenze

SuiteOSD bleibt die native TV-Bedien- und Darstellungsoberfläche des lokalen VDR. Ziel ist funktionale und optische Parität zum Webfrontend im lokalen Produktumfang, keine technische Kopie und kein weiterer Remote-TV-Client. Die [AGENTS.md](../AGENTS.md#5-native-architektur-public-api-v1-und-geräte-pairing) und [Architektur](architecture.md) sind verbindlich.

- Native VDR-Owner: Kanäle, Live-TV, EPG, Timer, Aufnahmewiedergabe, Aufnahmebearbeitung, Schnitt und lokale Einstellungen. Suchtimer bleiben bei epgsearch. Vorhandene native VDR-/Plugin-Menüs und deren Aktionslogik verwenden und optisch integrieren; keine HTTP-Migration.
- Suite-Core-Owner: zentrale Suche, Metadaten, Cover/Fanart, Mitwirkende, Serienzuordnung, Empfehlungen und Historie. Media Tools bleiben bis zu neuer Freigabe im Webfrontend. Nur die hierfür erforderlichen bestehenden Public-v1-/SSE-Verträge integrieren; tatsächliche Vertragslücken beim jeweiligen Owner schließen. Ein entfernter Core-Daemon ist als Suite-Dienst zulässig, nicht als Remote-Wiedergabe-/Timer-Backend.
- HbbTV/Teletext bleiben bei vorhandenen Plugins, Musik bei mp3, Bilder bei image_next. Seit der Maintainer-Entscheidung vom 10.12.2026 zusätzlich Music-/Image-Home-Rails gemäß HOME.MEDIA; bestehende Galerie und beide Sidebar-Einstiege erhalten. Kein eigener Player, Remote-Streaming, Remote-Live-TV, Remote-Aufnahmewiedergabe, Remote-Timer-/Suchtimer-Verwaltung oder Fork des Ausgabeplugins.
- Cover-Auswahl/-Editor einschließlich alternativer Kandidatenposter bleibt ausschließlich im Webfrontend; SuiteOSD zeigt kanonische Cover lesend, mit neutralem No-Artwork-Fallback bei fehlenden Bildern und vorhandener SSE-Invalidierung. Die lesende Bildergalerie bleibt erhalten.
- Bestehendes Geräte-Pairing, Rechtevergabe im Webfrontend, automatische Anmeldung und SSE vor Polling bleiben unverändert. Native Bedienung ist nicht von einer Core-Verbindung abhängig.

## Aktueller Nachweisstand

Produktcode: [SuiteOSD 4d7de19](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/4d7de19ceb725346fba19f8d795604629362a200), [CI #311](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47882896240): 14/14 erfolgreich, einschließlich VDR 2.8.3 und 2.8.4. Seriencover-Core: [2939263](https://github.com/hotzenplotz5/vdr-suite/commit/293926355b62a32f568255af1eac3a06e644df52), [API-Vertragstests #3515](https://github.com/hotzenplotz5/vdr-suite/actions/runs/47883257829) erfolgreich. [Core-Gesamt-CI #13954](https://github.com/hotzenplotz5/vdr-suite/actions/runs/47883257867) ist nicht vollständig erfolgreich (Build-Artefaktpfadprüfung); keine Core-Gesamtabnahme ableiten. Kein neuer Paket-/Installations- oder REAL-VDR/TV-Nachweis für diesen Produktcode. Detaillierte aktuelle Funktionsmatrix: [Webfrontend-Parität](webfrontend-parity.md).

## TV-Feinschliff 09.12.2026 (bestehende Gestaltung/Bedienung)

Freigegebener Fotovergleich: ruhige Webfrontend-Palette statt blauem Glow,
unveränderte Kachelgröße und Geometrie, EPG-Metadaten unter Artwork,
direkte native OK-/Rot-/Info-Bedienung ohne Mini-Buttons.
Abnahme: Raster-/Navigationsregressionen, VDR-2.8.3/2.8.4-Build,
isolierter nativer Aktionsnachweis und realer Fernseher.
Übergreifende Farbangleichung: native Menüs, EPG, Aufnahmen, Einstellungen,
Suche, Skin-Overlays und Bildergalerie (Raster und Karussell); keine Änderung
von Navigation oder Eigentümern. Isolierter Home-Fernbedienungsnachweis:
[CI #357](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48290318262),
`NATIVE_HOME_REMOTE PASS` für 7ab8e4c. Beide Upstream-Builds erfolgreich;
Resolute-Pakettest 2.8.3 erfolgreich, 2.8.4 durch Launchpad-HTTP-Abbruch fehlgeschlagen.
Neue Farbänderungen separat testen; reale TV-Abnahme ausstehend.
Kein neues Architekturprojekt; siehe [Designvertrag](approved-tv-home-design.md).

## Verbindlicher Restplan

Die bestehenden Phasen-IDs bleiben erhalten; kein Neustart und keine neue API-Finalisierungsphase. Prioritäten beziehen sich auf die verbleibende Arbeit, nicht auf eine Wiederholung implementierter Features.

| Phase | Priorität | Stand und verbleibende Umsetzung | Beobachtbarer Abschluss |
| --- | --- | --- | --- |
| OSD.0–7 | Basis / Restabnahme | Native Home-/Skin-/Menü-/Plugin-Basis, Galerie und Paketweg vorhanden. Native Kanal-/EPG-Bedienung, Plugin-Handoff, Settings und Ausgabeprovider vollständig prüfen. | Native Bedienbarkeit und Rückkehr zum TV, kompatible ABI, keine unnötigen API-Abhängigkeiten. |
| OSD.8 | Hoch | Gemeinsamer kanonischer Aufnahme-Hero einschließlich erweiterter Fakten, Poster/Fanart und Cast in Home, Browser, Suche und Replay implementiert; Bildergalerie für interaktive Aufnahme-/Suchdetails hinzugefügt; Replay-Galerie und native EPG-Details mit Metadaten/Artwork und Cast-Suche ergänzt; vollständige reale Darstellung offen. | Gleiche verfügbare Metadaten wie Web, native Aktionen, stabile Layouts und Fokus. |
| OSD.9 | Hoch | Cast-Navigation und asynchrone Porträts auch in Replay und lesenden Public-Suchdetails implementiert; Bildvollständigkeit und weitere Detail-Einstiege prüfen. | Mitwirkende vollständig, navigierbar und korrekt verknüpft; keine blockierenden Bildabrufe. |
| OSD.10 | Hoch | Personensuche und gemeinsame Aufnahme-/Cast-Details mit Rückkehrfokus implementiert; Trefferumfang, Reihenfolge, Paging und Bilder der Ergebnisliste mit Web vergleichen. | Lokale Aufnahme exakt auflösen und abspielen, lokale EPG-Aktion ausführen, Fokus wiederherstellen. |
| OSD.11 | Hoch | Globale Suche mit Aufnahmen/EPG/Personen, scrollbare EPG-Details, kanonischer Aufnahme-Hero und native Timeraktion implementiert; Ergebnisbilder und direkte Personensuche zwischen Aufnahme/EPG ergänzt; vollständige Ergebnisparität, Integration und TV-Abnahme offen. | Gleiche fachliche Treffer, lesbare Detailansicht und erreichbare native Aktionen. |
| OSD.12 | Hoch | Serien-/Staffel-/Episodenstruktur, manuelle Seriencover, Genre-Editor und Film-/Serien-/Episoden-Metadateneditor implementiert; Filmreihenname in Details. Serienhierarchie-Editor und Filmreihengruppierung in Home-Film-/Genre-Kacheln mit Core-Mitgliederansicht implementiert; Cover-Editor und Kandidatenbildauswahl sind nicht Teil des SuiteOSD-Umfangs (08.12.2026); reale Filmreihen-/Cover-/Titelparität offen. | Kanonische Auswahl und sichtbarer Readback wie Web; bestehende Suite-Owner statt zweiter Metadatenlogik. |
| OSD.13 | Mittel | Lokale Wiedergabe und Löschdialog vorhanden; Gelb in lokal zugeordneten Aufnahmedetails öffnet die native, auf die Aufnahme positionierte VDR-Verwaltung mit vorhandenem Editor (Ordner/Name/Priorität/Lebensdauer/Altersfreigabe, Schnitt und Schnittmarken). Bedien-/Readback-Abnahme und Gestaltungsdetails offen. Mehrfachauswahl/-aktionen auf Maintainer-Entscheidung vom 08.12.2026 nicht Teil des SuiteOSD-Umfangs. | Tatsächliche native Aktion und Readback, keine Public-v1-Aufnahmebearbeitungs-Migration. |
| OSD.14 | Hoch | Native Anlage aus EPG/Home/Suchdetail, Duplikaterkennung, gestaltete native Timerliste und epgsearch-Konfliktstatus vorhanden; Aktivierung und Editor im isolierten VDR nachgewiesen. Direkte Suchtimerliste und Konfliktmenü über epgsearch implementiert. Echte epgsearch-Bedienung (Editor, Vorschau, Verzeichnisse, Ergebnisaktionen), native Löschung und TV-Abnahme noch prüfen. | Alle vorgesehenen Timer-/Suchtimer-Aufgaben per Fernbedienung im Suite-Design nutzbar; vorhandene VDR-/epgsearch-Owner führen Aktionen aus, kein API-v1-Timer-/Suchtimer-Client. |
| OSD.15 | Zurückgestellt | Keine Media Tools im SuiteOSD (einschließlich Sidebar und Encoding-/Addon-Aktionen). Bestehende Funktionen im Core/Web bleiben erhalten. | Nur nach ausdrücklicher neuer Freigabe wieder aufnehmen. |
| OSD.16 | Fortlaufend | Home: Inline-Random-Folder implementiert, verfügbare Cover vollständig, Ladezeiten, stabile Rails, Fokus, Detailgestaltung; lokale Wiedergabehistorie mit tatsächlichem Core-Fortschritt synchronisieren. Bestehende Performance-/Designkorrekturen und TV-Feedback aus den Nachweisen weiterführen. | Web-Reihenfolge und Datenparität, kein unnötiger Neuladevorgang, gemessene reale D-Pad-/Ladezeiten, freigegebenes Design. |
| OSD.17 | Abschluss | Gemeinsame Debian-/Ubuntu-Paketierung und vollständige TV-/Fernbedienungsabnahme auf VDR 2.8.4 mit realem Ausgabeprovider; zuvor offene Basis-/Produktfunktionen schließen. | Separater UNIT/CONTRACT-, PRODUCTION-INTEGRATION-, BUILD-, CI-, PACKAGE/INSTALL- und REAL-VDR/TV-Nachweis. |

OSD.14 ist ein natives Bedien-/Darstellungsarbeitspaket. Es verlangt keinen zweiten Timereditor, wenn das vorhandene native Menü die Aufgabe im Suite-Design erfüllt. VDRs vorhandene Peer-Semantik bleibt erhalten. Für epgsearch-Vorschau und Konflikte tatsächliche native Schnittstellen/Bedienpfade prüfen; nicht vorhandene Funktionalität ausdrücklich ausweisen, nicht ungeprüft eine neue API-Integration starten.

Reihenfolge: offene Home-/Detail-/Suchparität und native Timer-/Suchtimerparität priorisieren, dann native Aufnahmebearbeitung, verbleibende Metadatenfunktionen und lokale Historienrückmeldung. Performance und Regressionen laufend berücksichtigen; abschließende Geräteabnahme erst mit verifiziertem Paket. Keine neuen Branches, Gates oder Rechte.

## OSD.10/11/14 – Native Timer aus EPG-Suchtreffern (07.12.2026)

Produktcode [cd672bd](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/cd672bd23975e5190045e83ffe78f4a5a83489ed), Integrationsfixture [2215d95](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/2215d9551b4cc93aaefd3187fed4da5e35301331). Rot/Record öffnet im EPG-Suchdetail die Bestätigung, OK ruft den vorhandenen nativen VDR-Timerowner auf, Zurück bricht ohne Mutation ab. Exakte lokale Zuordnung über kanonische Sender-ID, dezimale Event-ID und Start-/Endzeit unter den bestehenden VDR-Locks; keine Titel-/Sendername-Heuristik, keine neue API oder Rechte. Native Duplikaterkennung, bestehende Peer-Semantik und bestätigter Readback bleiben erhalten. Zurück stellt Suchauswahl und Paging wieder her.

Akzeptanz: Treffer aus lokaler EPG-Projektion, Bestätigung/Abbruch, falsche/veraltete Event-Identität, Duplikat und sichtbares Ergebnis im Suchdetail. Headless-Navigation und Identitätsprüfungen erfolgreich in [CI #313](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47891439668); erweiterte native Fixture speist ausschließlich einen isolierten VDR per PUTE, bedient die echte Fernbedienungskette und prüft tatsächliche LSTT-Timer sowie OSD-Flush. [CI #314](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47891969960): zum Zeitpunkt dieses Eintrags noch nicht vollständig abgeschlossen. Produktiver yaVDR, Paket und REAL-VDR/TV bleiben NOT_VERIFIED; keine echte Timeranlage am Nutzergerät.

## OSD.14 – Native Timerliste und epgsearch-Handoff (07.12.2026)

[b432dcd](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/b432dcdb5fb1409c345b283455268593609bdf76): Timerstatus, Sender, Datum und Zeitspalten im Suite-Skin; ausgewählter Timer mit Priorität/Lebensdauer, letzter epgsearch-Konfliktstatus. VDR-Owner und dessen Tasten unverändert. [CI #317](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47894103341), Kandidat `f4cc6913db9a30d97d4785afa517f1d19225ac56`: 14/14 erfolgreich, Log des [VDR-2.8.4-Jobs](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47894103341/job/146891897541) bestätigt NATIVE_SEARCH_TIMER PASS und NATIVE_TIMER_MENU PASS (native Aktivierung, Editor, echter LSTT-Readback und fehlendes optionales epgsearch). Paket-/Load-Test isoliert erfolgreich; produktive Installation/TV nicht erfolgt.

[166b90d](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/166b90d51ceb6f21a3c6f6e30d3bb064b62ac0b0): Suchtimer-Sidebar startet weiterhin epgsearchonly, sofern geladen; ohne Wrapper wird der vorhandene epgsearch-Dienst Epgsearch-searchmenu-v1.0 direkt verwendet, allgemeines Hauptmenü bleibt Fallback. Gelb bei fokussiertem Timer-/Suchtimer-Eintrag öffnet Epgsearch-conflictmenu-v1.0. VDR-Hauptschleife schließt SuiteHome vor Erstellung des nativen cOsdMenu; kein zweiter OSD- oder Timer-Owner. Native Vorschau, Bearbeitung und Suchlogik verbleiben bei epgsearch. Upstream-Nachweis: epgsearch [0118b41, services.h](https://github.com/vdr-projects/vdr-plugin-epgsearch/blob/0118b4129c3601c04c7483f2fd04b604d4a2a980/services.h), epgsearch.c und menu_search.c. [CI #318](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47895820446) läuft; [c94d4bd](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/c94d4bdc0c8cf8f7df44ac5c44f5051a25865644) ergänzt echten VDR-Handoff-Test mit einem ausdrücklich simulierten epgsearch-Service-Owner. Reales epgsearch und TV-Abnahme NOT_VERIFIED.

## OSD.16 – Ordner entdecken (07.12.2026)

Die Home-Reihe direkt nach den Aufnahmeordnern zeigt die Inhalte eines zufällig gewählten nichtleeren echten Ordners inline. Die Auswahl bleibt bei Readbacks stabil, solange der Ordner vorhanden ist; Hauptverzeichnis und leere Ordner sind keine Kandidaten. Bestehende asynchrone Public-v1-Ordnerprojektion, native Offline-Zuordnung, Karten, Paging, SSE-Invalidierung und Wiedergabewege werden wiederverwendet. Keine automatische Navigation in ein Untermenü; drei sichtbare Rails, Sidebar und bestehende übrige Home-Reihen bleiben erhalten. Web-Referenz: home-recording-discovery.js, selectRandomFolder / scheduleRandomFolderInline. Implementierungsstand, Funktions-/TV-Abnahme später gemäß Maintainer-Auftrag. Media Tools bleiben zurückgestellt.

## OSD.13 – Native Aufnahmeverwaltung aus Suite-Details (07.12.2026)

Gelb in lokalen Aufnahmedetails (Home, Aufnahmenbrowser, Suche) übergibt die exakt zugeordnete native Aufnahme an VDRs `cMenuRecordings::SetRecording` und `cMenuMain(osRecordings,true)`. SuiteHome wird vor der Menüerstellung geschlossen. VDR öffnet die Ordnerhierarchie und positioniert die Auswahl; der Nutzer öffnet dort Info/Blau und im Info-Menü erneut Blau für den bestehenden Aufnahmeeditor. Kein automatisch eingespeister Editier-/Löschbefehl und keine eigene Datei-/Schnittlogik. Vor und nach der Übergabe wird der native Dateiname im VDR-Aufnahmebestand geprüft; fremde Public-v1-Treffer ohne lokale Zuordnung erhalten keinen Einstieg. VDR-eigene Menüaktionen, Rückkehr und Bestätigung bleiben erhalten. Auch laufende/bearbeitete Aufnahmen aus dem vorhandenen Löschdialog nutzen den gezielten Handoff. Referenz: upstream VDR 2.8.4 menu.h/menu.c (cMenuMain, cMenuRecordings, cMenuRecordingEdit), öffentlicher Einstieg ebenfalls in 2.8.3. Kein Core-/API-Wechsel. Implementierungsstand; Test und TV-Abnahme später. Historisch offene Mehrfachaktionen sind gemäß Maintainer-Entscheidung vom 08.12.2026 nicht mehr Teil des SuiteOSD-Umfangs.

## OSD.8/9 – Mitwirkenden-Porträts in der Replay-Info (07.12.2026)

Die interaktive Aufnahmeinfo während nativer VDR-Wiedergabe übernimmt die nachgewiesene kanonische Aufnahmeidentität aus ihrem bestehenden Detail-Readback und lädt die Porträts der sichtbaren Cast-Karten über denselben authentifizierten Artwork-Transport wie Home/Aufnahmedetails. Ein asynchroner Worker pro Ansicht, maximal 24 Cache-Einträge, Fortsetzung beim horizontalen Scrollen, Abbruch beim Schließen und bestehende 401/403-Semantik; keine Netzwerkabfrage in der Zeichenfunktion selbst. Der Posterplatz bleibt beim Laden und bei fehlendem Poster stabil. Keine neue API, kein eigener Player, keine neuen Berechtigungen. Akzeptanz: Info während lokaler Wiedergabe, sichtbare Porträts, Scrollen über sechs Personen, Personensuche per OK und Rückkehr; fehlende Bilder dürfen die Bedienung nicht verhindern. Build, Funktions- und TV-Abnahme zurückgestellt. Weitere Detail-/Metadatenparität bleibt offen.

## OSD.8/12 – Erweiterte kanonische Detailfakten (07.12.2026)

Die gemeinsame Aufnahmeinfo (Home, Aufnahmenbrowser, Suche, Replay und native passive Aufnahmeinfo) zeigt zusätzliche Fakten aus dem bestehenden Public-v1-Detail: Filmreihenname, Originaltitel, Tagline, vollständige Daten, Produktionsländer, Netzwerke, Produktionsstatus, absolute Episodennummer, Bewertungsanzahl, bekannte Aufnahmedauer und Größe. Weitere Informationen stehen am Ende des vorhandenen scrollbareren Beschreibungstexts; kein neuer Menü-Owner und keine API-Änderung. Unbekannte Werte werden ausgelassen. Providerlaufzeit und gemessene Aufnahmedauer bleiben getrennt. Eingaben: vorhandene backendgebundene Detailprojektion; Ausgabe: Text mit identischer Scrollgrenze in den drei Darstellungs-Ownern. Keine neue Filmreihen-Gruppierung oder Zuordnungsmutation; diese bleiben OSD.12-Restarbeit. Modell- und HTTP-Fixtures ergänzt, Ausführung/Build/TV gemäß Maintainer-Auftrag zurückgestellt.

## OSD.10/11 – Vollständig scrollbarere Suchdetails (07.12.2026)

EPG-Suchdetails und kanonische Aufnahmetreffer ohne exakte native Zuordnung verwenden den vorhandenen Textumbruch mit sichtbarer Zeilenposition und Pfeiltasten zum Scrollen. Öffnen eines Treffers startet oben; Rückkehr behält die Suchauswahl. Der lesende Public-Aufnahmedetailpfad zeigt nun auch die erweiterten Metadatenfakten. Timerbestätigung/Abbruch und native Wiedergabezuordnung bleiben unverändert; keine Fernwiedergabe. Akzeptanz: lange EPG-Texte bis zum Ende, Public-Aufnahmedetails mit zusätzlichen Fakten, Rückkehr zur Trefferposition und unveränderte native Timeraktion. Navigationstest ergänzt, nicht ausgeführt; Build/Funktions-/TV-Abnahme zurückgestellt. Artwork in diesem Public-Detailpfad bleibt offen.

## OSD.8–11 – Gemeinsamer Hero für lesende Public-Aufnahmesuchdetails (07.12.2026)

Aufnahmesuchtreffer ohne nachgewiesene lokale Wiedergabezuordnung zeigen die bereits gelesenen kanonischen Metadaten nun im gemeinsamen Aufnahme-Hero mit Poster, Fanart und navigierbarer Cast-Leiste. Bilder werden nach der Textanzeige über die vorhandenen backendgebundenen Artwork-Routen asynchron gelesen; sichtbare Porträts folgen der Auswahl, maximal 24 Einträge. Keine beliebigen Bild-URLs, kein zweiter Index und keine Fernwiedergabe. Auswahl, Beschreibungsscrollen und Rückkehr aus einer Personensuche bleiben erhalten. Bei Verlassen der Detailansicht werden die Worker abgebrochen/aus dem UI-Lebenszyklus entfernt; keine Wiederholung eines Auftrags im Leerlauf. Bei 401/403 gilt die bestehende Artwork-/Detail-Autorisierungsbehandlung. Akzeptanz: Metadaten vor Bildern, lange Beschreibungen, Porträts über sechs Personen, Personensuche und Rückkehr, fehlende Bilder, unverändert keine lokale Wiedergabe ohne Identitätsbeweis. Navigationstest ergänzt; Ausführung/Build/TV zurückgestellt.

## OSD.12 – Manueller Genre-Editor (07.12.2026)

Taste 0 in den lokal zugeordneten Aufnahmedetails aus Home, Browser oder Suche öffnet den Genre-Editor. Die vorhandene kanonische Native-Match-Auflösung bindet die Aufnahme, der Core liefert die vollständige auswählbare Genre-Liste und das aktuell manuelle Genre über GET /api/v1/backends/{backendId}/recordings/metadata/genre. OK speichert die ausgewählte ID oder entfernt mit leerer ID nur das manuelle Genre über denselben POST-Owner. Automatische Genres bleiben unangetastet. GET nutzt recordings.view, POST den bestehenden metadata.recording.assign Grant; keine neuen Rechte oder Browser-Login. Erfolg ausschließlich nach bestätigtem Backend-/Recording-/Genre-Readback. Unklarer POST-Ausgang: einmaliges GET, keine automatische Wiederholung; bei weiterhin unklarem Ausgang letzte zulässige Anzeige markieren und mit Blau/OK autoritativ neu lesen. Bestimmte Ablehnung belässt die lesbare Auswahl; 401 entfernt sie. Profilbindung gilt über Lese-/Schreibvorgang, gehaltenes OK löst keine weitere Mutation aus. UI kehrt per Zurück unabhängig von laufender Arbeit zurück. Bestehende SSE-Präsentationsinvalidierung bleibt maßgeblich. Akzeptanz: aktuelle Auswahl, Scrollen, Speichern/Entfernen, fehlende Rechte, Readback und Rückkehr. HTTP-Fixture für GET/POST/clear/403 ergänzt, nicht ausgeführt; Build/Funktion/TV zurückgestellt. Film-/Serien-/Cover-Editoren bleiben offen.

## OSD.12 – Manueller Film-/Serien-Metadateneditor (07.12.2026)

Taste 1 in lokalen Aufnahmedetails öffnet den Suite-eigenen Editor mit vorhandener D-Pad-Tastatur. Titel bearbeiten, Film/Serie umschalten, bestehende Core-Kandidaten in Originalreihenfolge (Web-Limits 12/20) lesen, Film oder Serie wählen bzw. Staffeln und Episoden durchlaufen, explizit bestätigen, bestehende manuelle Zuordnung entfernen. Die Native-Match-Auflösung bleibt Grundlage; GET manual liefert den aktuellen Zustand und die echte Revision. POST assign/withdraw mit erwarteter Revision, danach einmaliges GET manual und Vergleich der Identität/Revision; Konflikt oder unbestätigter Readback führt zur expliziten Neuauswahl, keine automatische Mutation. Bestehende Geräteberechtigungen und Serverprofilbindung, keine neuen Provider-Zugriffe aus dem OSD, keine neue API. Text-Kandidaten mit Titel, Datum und Beschreibung; Kandidatenposter sowie gesonderter Serienhierarchie-/Cover-Editor bleiben offen. Akzeptanz: bestehende oder fehlende Zuordnung, Film/Serie/Staffel/Folge, Rückkehr zur vorherigen Auswahl, explizite Speicherung/Entfernung, Revision/Fehler und sichtbarer Readback; HTTP-Fixture für Serie/Staffel/Folge/Assign/Withdraw/GET ergänzt, nicht ausgeführt. Build-/Funktions-/TV-Abnahme zurückgestellt.

## OSD.12 – Serienhierarchie-Korrektur (07.12.2026)

Taste 2 aus den lokalen Aufnahmedetails öffnet den Editor. Exakte Aufnahmeidentität und aktuelle Serien-Genre-Projektion liefern automatische Staffel/Folge und vorhandene Override-Revision. Staffel, Pilot/Miniserie, TV-Filme/Specials und eigene Gruppe mit D-Pad-Tastatur, Folgenbereich und Sortierung; Rot speichert, Gelb stellt automatische Hierarchie wieder her, Blau liest neu. Vorhandener Public-v1 POST series-hierarchy und autoritativer Collection-Readback; keine Änderung nativer Dateinamen oder automatischer Scraper-Hierarchie. Kein neuer API-Vertrag, keine neue Fachlogik. HTTP-Fixture für Member-Read/Set/Clear ergänzt, nicht ausgeführt. Kodi/Plex-Vergleich, Build/Funktion/TV NOT_VERIFIED.

## OSD.8/11 – Aufnahmebilder und offene Cover-Vertragsgrenze (07.12.2026)

Web-Bilder-Owner recordings2-metadata-view.js: bevorzugtes Bild und vorhandene metadata.images. Taste 3 öffnet die native Bildansicht aus lokalen oder lesenden Public-Suchdetails. Kanonische IDs in Core-Reihenfolge (bevorzugtes Bild zuerst, Duplikate entfernt); eine asynchrone Binäranfrage für das fokussierte Bild, proportionaler Bildaufbau, Links/Rechts und Zurück, expliziter Retry. Kein direkter Provider-URL-Aufruf; 401/403 entfernen die betroffene Ansichtsdaten. HTTP-Fixture für Galerieprojektion ergänzt, nicht ausgeführt. Replay-Einstieg und echte TV-Abnahme offen. Seriencover-Anzeige verwendet weiter den bestehenden sc1_-Artwork-Vertrag. Der Web-Cover-Editor schreibt über /api/backends/{backendId}/settings/series-artwork (Grant backend.settings.series-artwork.modify) und lädt Kandidatenbilder über dessen candidate-image-Unterroute; keine entsprechende Public-v1-Schreib-/Kandidatenbildroute am Core-HEAD 293926355b62a32f568255af1eac3a06e644df52 nachgewiesen. Der Geräteclient sendet seine Credentials nur an Public-v1. Der Editor benötigt einen belegten Gerätevertrag beim bestehenden Core-Owner, keine Browser-Anmeldung oder neue lokale Cover-Logik. Kodi/Plex-Vergleich, Build/Funktion/TV NOT_VERIFIED.

## OSD.12/16 – Automatische Serien-Metadaten-/Cover-Ergänzung (07.12.2026)

Web-Fix 6154180 und Regressionstest 604d51a geprüft: Kompaktprojektion sofort darstellen, für unvollständige Serien (fehlendes Cover oder fehlende native Metadaten) je eine repräsentative Folge über GET Public-v1 Recording Detail nachlesen. SuiteOSD übernimmt explizite Serientitel sowie verfügbare exakte Poster-ID nur bei fehlendem Cover; manueller sc1_-Cover-Vorrang, Backend-/rec-ID-Bindung und opaque Gruppenschlüssel bleiben erhalten. Ein asynchroner Worker, ein Versuch je Gruppe/aktuellem Rail-Readback, fokussierte Gruppen priorisiert; Ergebnisse einzeln anwenden und bestehende Auswahl anhand des Gruppenschlüssels wiederherstellen. SSE invalidiert wie bisher, kein Status-Polling oder zusätzlicher Provider. HTTP-Fixture für fehlende Metadaten/Cover, Erhalt manueller Cover, erneute Abfrage vollständiger Gruppen und 403 ergänzt. Keine Core-Änderung. BUILD/UNIT/REAL-VDR/TV noch nicht nachgewiesen; lokale GitHub-Netzauflösung fehlte.

## OSD.10/11 – Direkter Wechsel der Personensuche zwischen Aufnahmen und EPG

Maintainer-Feedback: nach Wahl einer Person müssen beide Trefferbereiche einschließlich Sendetermin erreichbar sein. Einstieg aus Cast, Replay und Personentreffer nutzt vorhandene autorisierte split Public-v1-Suche für beide Bereiche, getrennte Verfügbarkeit/Counts, sofortiger Wechsel auf bereits geladene erste Seiten per Grün bzw. Links/Rechts; Hoch/Runter wählt Treffer, Gelb/Blau blättert. Grün in Aufnahme-/EPG-Details wechselt ohne neue Eingabe; aktiver Cast/Timerdialog bleibt zuständig. EPG-Zeit, Sender, Person und Folge werden angezeigt; weiterhin generische Core-Suchtreffer mit vorhandener Personenevidenz, keine erfundenen reinen Schauspieler-Gesamtzahlen oder neuer Suchindex. Teilfehler nicht als Null Treffer ausweisen. Native Timer- und Wiedergabewege unverändert. Gezielte Navigations-/HTTP-Assertions ergänzt; CI/REAL-VDR/TV separat.

## OSD.10/11 – Bildvorschau der Suchtreffer

Vorhandener Public-v1 Such-/Artwork-Vertrag am Core 604d51a: bevorzugte Aufnahme-ID (bzw. vorhandene Artwork-Liste bei Availability-Hinweis), EPG-Bild über direkte vorhandene kanonische EPG-Artwork-Route, Personenporträt mit eigener rec-/artwork-ID aus der Recording-Suchprojektion. Kein Legacy-URL-Fallback, keine neuen Rechte oder Provider. EPG-only-Personen ohne belegten Portraitverweis bleiben Platzhalter (split GET erlaubt keinen Recording-Zugriff über epg.view). Feste Bildspalte, fokussierter/sichtbarer Treffer zuerst, ein asynchroner Worker, begrenzt auf aktuelle Suchseite; leere/fehlgeschlagene Bilder werden bis zum nächsten Suchkontext nicht wiederholt. Kontextwechsel beendet alte Bildaufträge, Readback berührt keine Auswahl oder Timer-/Wiedergabelogik. HTTP-Fixture für EPG-Bildbytes/403 und kanonische Bildreferenzen ergänzt; BUILD/REAL-VDR/TV separat.

## OSD.8/9 – EPG-Details mit bestehenden Metadaten und Mitwirkenden

Core 604d51a: GET /api/v1/epg/event enthält ausschließlich native EPG-Fakten und Revision (kein Rich-Cast). Vorhandene native TVScraper-Fokusprojektion wird für Home, Zeitleiste und exakt lokal korrelierte Suchtreffer wiederverwendet; kein zweiter Scraper oder Core-Eingriff. Public-Suchdetail lädt bevorzugtes EPG-Artwork asynchron, direkter Bildowner bei 404, kein Legacy-Fallback. Text scrollbar, Blau öffnet verfügbare Mitwirkende, OK startet vorhandene kombinierte Personensuche; native EPG-Daten und Timerbestätigung bleiben erhalten. Nicht lokal korrelierte Treffer zeigen nur öffentliche Suchfakten und gegebenenfalls gemeldete Person, keine erfundenen Metadaten. HTTP-/Modelltests ergänzt; Kodi/Plex-Vergleich, realer TV-Test und vollständige entfernte Rich-EPG-Parität NOT_VERIFIED.

## OSD.14 – Native Timerlöschung und Suchtimer-Owner-Abgleich

VDR 2.8.4 menu.c cMenuTimers::ProcessKey/::Delete: Gelb ruft vorhandene Löschung mit Interface::Confirm auf, OK bestätigt; Abbruch lässt Timer unverändert, VDR prüft Remote/Recording-Fall selbst. Vorhandenes Suite-Skin-Menü unverändert. Isolierter vorhandener VDR-Diagnosetest erweitert um echte Tasten, Bestätigungs-Flush, Abbruch/Bestätigung und LSTT-ID-Readback. Zusätzlich EPG-Mitwirkenden-Einstieg, Umschalten beider Suchbereiche, Rückkehr und bevorzugtes EPG-Artwork im vorhandenen Native-Home-Fixture. Kein Test auf produktivem Timerbestand.

Upstream epgsearch `0118b4129c3601c04c7483f2fd04b604d4a2a980`: epgsearch.c liefert über Epgsearch-searchmenu-v1.0 cMenuEPGSearchExt (menu_search.c: Edit/New/Delete/Actions; OK/Blau Aktionen, Rot Editor); menu_searchedit.c enthält Directory/Select; menu_searchactions.c Search -> cMenuSearchResultsForSearch; Konflikt-Service erzeugt cMenuConflictCheck. epgsearchonly delegiert an vorhandenen Service. Native SuiteOSD-Übergabe ruft genau diese Owner auf; kein zweiter Editor. Tatsächlich installierte epgsearch-Version und vollständige Bedien-/TV-Abnahme noch offen; bestehende Fixture ist kein echtes epgsearch-Plugin. CI-/Diagnoseausführung separat.

## Umfangsentscheidung OSD.13 (08.12.2026)

Mehrfachauswahl und Sammelbearbeitung von Aufnahmen werden im nativen TV-OSD ausdrücklich nicht benötigt und entfallen aus der Roadmap. Die bestehende native Einzelaufnahmeverwaltung einschließlich Löschen, Umbenennen, Verschieben und Schnitt bleibt erhalten. Webfrontend und Core bleiben unverändert. Nächste Entwicklungsprioritäten: Filmreihengruppierung und Synchronisierung des lokalen Wiedergabefortschritts; Cover-Auswahl bleibt im Web. Die verbleibende Einzelaufnahme-Abnahme bleibt offen.

## OSD.8 – Replay-Bildergalerie und geprüfte Vertragslücken (08.12.2026)

Taste 3 in der Replay-Info öffnet dieselbe kanonische Galerieprojektion (preferredArtwork/images, exakte Recording-/Artwork-ID) wie die interaktiven Aufnahmedetails. Bildweise Navigation mit Links/Rechts, Blau lädt das aktuelle Bild erneut, Zurück schließt nur die Galerie. Ein asynchroner Worker, begrenzte Bildgröße, Abbruch beim Schließen, keine neue Mediensitzung. 401/403 entfernen die Galerieprojektion; Cast und Wiedergabe bleiben unverändert. Modellassertionen für leere/einzelne/wrappende Galerie ergänzt. Echter TV-Test offen; Kodi/Plex nicht erneut verifiziert.

Core-Stand 604d51ab8a7818577a0f23998297d49d05698a29, OpenAPI und Web-Owner geprüft: collectionName ist eine Detailanzeige (recordings2-metadata-view.js), keine belegte kanonische Filmreihen-ID/-Liste; kein gruppenweiter Detailvollscan oder Titelmatcher. Seriencover-Kandidaten/Schreiben verbleiben beim bestehenden Backend-Settings-Owner ohne belegten Public-v1-Gerätevertrag. Device-progress POST verlangt für positive Position eine aktive exakt zugeordnete Device-MediaSession (api/device-recording-playback.md, P1). Eine zusätzliche Streaming-Session nur zum Schreiben widerspräche der nativen Produktgrenze. Lesende Continue/Recent-Projektionen bleiben erhalten. Für diese drei Lücken ist eine gezielte Klärung beim bestehenden Core-Owner notwendig; keine neue API oder Änderung bestehender Grants in diesem Plugin-Commit.

## OSD.12 – Filmreihengruppierung (08.12.2026)

Core [f9cc186](https://github.com/hotzenplotz5/vdr-suite/commit/f9cc18634be488ab55c621984ab31a189c35811c) und [bd2b07d](https://github.com/hotzenplotz5/vdr-suite/commit/bd2b07d944302dc14aa848e518c264611b52bffa): optionales movieCollection-Objekt mit opaker, backendgebundener mc1_-Identität aus persistiertem Provider/Collection-ID; keine Titelfaltung oder native Pfade. Home-Film- und Nicht-Serien-Genre-Seiten gruppieren ihre sichtbaren Mitglieder, bleiben in bisheriger Reihenfolge und behalten die Core-Seitenzahlen. Ein Gruppenposter stammt von einem echten Mitglied. OK öffnet die vollständige aktuelle, separat paginierte Gruppenmitgliedschaft über den vorhandenen Recording-Read, auch außerhalb des Genre-/Jahresfilters; jeder Film öffnet seine native Aufnahmeinfo. Eine Gruppe kann auf mehreren Elternseiten erscheinen; keine vorgetäuschte Gesamtanzahl auf der Kachel und kein Detailvollscan. Fehlende Gruppenevidenz/älterer Core lässt einzelne Filme unverändert. Native Aufnahmenverwaltung, Verlauf, manuelle Metadaten und Grants bleiben unverändert. HTTP-/Modelltests ergänzt; CI/BUILD/PRODUCTION-INTEGRATION/REAL-VDR/TV separat nachzuweisen. Cover-Editor bleibt offen. Kodi/Plex-Vergleich nicht erneut verifiziert.

## OSD.12/16 – Cover-Anzeige ohne Cover-Editor (08.12.2026)

Maintainer-Entscheidung: Cover-Auswahl und Kandidatenbilder nicht im Ausgabeplugin anbieten; bestehende Web-Funktionen unverändert. Keine neue Device-Schreibroute oder Grant-Erweiterung. Lesende Galerie, kanonische Cover und vorhandener SSE-Readback bleiben erhalten. Aufnahme-/Serien-/Filmreihenkacheln und der native Aufnahmenbrowser nutzen bei fehlenden Poster-Pixeln den vorhandenen neutralen Filmsymbol-Stil mit No-Artwork-Text; beim Laden eigener Text. Die gemeinsame Detailansicht verwendet denselben Fallback. Keine Platzhalter als echte Assets speichern, keine zusätzlichen Bildabfragen; Ordner/Genre/Weitere bleiben normale Textkarten. [Filmreihen CI #346](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48042811807) 14/14 erfolgreich, einschließlich VDR 2.8.3 und 2.8.4. Neuer Fallback-Labeltest ergänzt; neuer Build und reale Darstellung noch nicht verifiziert. Die historischen Cover-Editor-Restpunkte sind damit keine aktiven Anforderungen mehr. Nächstes Arbeitspaket: native Wiedergabehistorie, ohne zusätzliche MediaSession.

## OSD.16 – Native Replay-Position und bestehender Fortschritts-Read (08.12.2026)

Native VDR-Owner: VDR 2.8.4 dvbplayer.h/dvbplayer.c und menu.c; GetFrameNumber liefert die chronologische Frameposition des Players, nicht eine Uhrzeit oder den zurückgesetzten Resume-Index. Die vorhandene cSuiteReplayControl erfasst begrenzt während normaler VDR-Tasten-/Idle-Verarbeitung, beim Pause-/PlayPause-Wechsel, beim Info-Einstieg und vor Stop/Back/Blau. Kein neues Polling des Servers, keine eigene Wiedergabe, keine erzwungene FastResponse. Replay-Info zeigt den lokalen Positions-/Dauer-Snapshot beim Öffnen, unbekannte/ungültige Messung bleibt unbekannt; ein letzter Frame ist keine bestätigte Fertigstellung. Stop-Beobachtung wird nicht als Core-Erfolg behauptet. Tests für Null, ungültige Frames/FPS, NTSC und Überlauf ergänzt.

Der vorhandene autorisierte GET /api/v1/recording-playback-sessions/progress wird im Geräteclient als strikt identitätsgebundener Revisions-Read einschließlich Null-Tombstone implementiert. Dieser vorbereitete Client-Read wird noch nicht automatisch bei jedem Replay angefordert; kein nutzloser HTTP-Aufruf ohne autorisierten Writer. Kein POST, keine zusätzliche Mediensession, kein Grant, keine Änderung der bisherigen Streaming-Sicherheitsprüfung.

Offener Core-Owner-Vertrag: positive Device-POSTs benötigen die aktive exakt zugeordnete MediaSession; nativeMatchProof ist laut DaemonRuntimeInitialization.cpp nur Gleichheitsbeweis und kein Credential. Ein nativer Schreibpfad muss einen vertrauenswürdigen nativen Backend-Beleg (bestehende SuiteBridge-/Agent-Ownership), aktuelle Device-/Account-Bindung, Backend-Grant, rec-ID, CAS und Activity-/Progress-SSE zusammenführen. Private native Pfade nicht in öffentlichen Status/Logs; keine neue Human-Login- oder pauschale Device-Bypass-Route. Die bestehende ContinueWatching/RecentlyWatched-Persistenz bleibt Owner. Ohne diesen Vertrag bleiben lokale VDR-Resume-Dateien und die lesenden Core-Historien unverändert. Kein behaupteter Core-Write oder REAL-VDR/TV-Nachweis. No-Artwork-CI [#347](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48065664874) 14/14 erfolgreich.

Core [ef4db95](https://github.com/hotzenplotz5/vdr-suite/commit/ef4db95b2ece7d5ed0798988daf5f0095633f921) ergänzt im bestehenden Progress-GET die Revision der im selben DB-Kontext autorisierten Device-/Playback-Account-Bindung. Geräteclient liest diese zusätzliche Revision strikt und unterscheidet ältere Server (fehlend) von ungültigen Werten. Künftige native Writes müssen beide Revisionen (Recording und Kontobindung) prüfen. Der Streaming-POST bleibt unverändert. [CI #348](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48072829793) für 7f38994: 14/14 erfolgreich, einschließlich VDR 2.8.3 und 2.8.4. Neuer Binding-Read und Core-Commit: CI separat; kein nativer Schreibpfad, kein neuer Grant und keine TV-Abnahme.

## Historische Entwicklungsnachweise

Die nachfolgenden ursprünglichen Roadmap-Phasen, Messungen, CI-Links und Fortschrittsberichte bleiben zur Provenienz erhalten. Sie beschreiben den jeweiligen damaligen Stand; frühere offene Home-/Seriencover-Angaben, Human-Login-/Socket-Architektur oder technische API-Migrationsziele sind **keine aktuelle Arbeitsanweisung**. Bei Widersprüchen gelten die aktuelle Produktgrenze und der Restplan oben.

### Ursprünglicher Roadmap-Stand

Stand: 2026-11-26 · Basis: separates `hotzenplotz5/vdr-plugin-suiteosd` Repository, `main`. `vaapivideo` wird nicht geforkt.

| Slice | Umsetzung | Beobachtbarer Abschluss |
| --- | --- | --- |
| **OSD.0 – Dokumentation** | Ziel, Eigentümer, Addon-Arten, Hardware- und Autorisierungsgrenzen | README, Architektur, UI-Vertrag, Roadmap im Repo |
| **OSD.1 – Minimales VDR-Plugin** | VDR-Plugin-Metadaten, Einstieg ins Hauptmenü, eigene native OSD-Ansicht, Standard-Makefile | Gegen installierte VDR-Header gebaut; Menü auf realem VDR sichtbar, Back funktioniert |
| **OSD.2 – Suite-Skin** | VDR-`cSkin`-Implementierung für Standardmenüs, Status-/Wiedergabeanzeige, Theme; Fallback auf einfache OSD-Flächen | Keine Änderungen am Ausgabeplugin, korrekte Standardmenüs/TV-Rückkehr |
| **OSD.3 – Native VDR-Integration** | Lokale VDR-Kernmenüs und `epgsearch`-Suchtimer direkt anbinden, ohne Public API v1; echte Navigations- und Datenparität prüfen | EPG, Timer, Aufnahmen, Suchtimer auf realem VDR funktional, ohne HTTP-Umweg |
| **OSD.4 – Plugin-Handoff** | Teletext- und HbbTV-Start-/Fokusrückgabe an die vorhandenen Plugins | Teletext-Farbtasten, HbbTV-Browser+Video, Exit und Live-TV stabil |
| **OSD.5 – Medien** | Media Tools und Image-Galerie über bestehende lokale Suite-Dienste; Datei-/Stream-Wiedergabe über den vorhandenen VDR-/Ausgabeplugin-Player | Importstatus, Bildanzeige, Video-Wiedergabe, Audio/Seek und TV-Rückkehr |
| **OSD.6 – Addon-Erweiterbarkeit** | Einheitlicher UI-Katalog auf Basis tatsächlich vorhandener Capability-/Plugin-Informationen statt eigener Business-Logik | Neue Suite-Funktion kann mit dokumentiertem Präsentationsadapter hinzugefügt werden |
| **OSD.7 – Paketierung & Abnahme** | Debian-/Ubuntu-Plugin-Paket, Source/ABI/Installer-/Real-VDR-Test | Install/Upgrade/Remove auf yaVDR; vaapivideo und alternativer OSD-Provider geprüft |

## Reihenfolge und Grenzen

- OSD.0/OSD.1 liegen im Quellcode vor; OSD.2 (Skin), OSD.3 (lokale Integration) und Teile der späteren Integration sind begonnen. Alle Phasen benötigen weiterhin ihre jeweils beschriebene echte Geräte-/Funktionsabnahme.
- `vdr-plugin-suiteosd` braucht keine veränderte `vaapivideo`-Quelle. Es soll auch mit anderen VDR-OSD-Providern funktionieren.
- Bei OSD.2 die verfügbaren OSD-Flächen/TrueColor-Fähigkeiten am echten Gerät nachweisen.
- **Rendering-Entscheidung (25.11.2026):** Native VDR-OSD-API und der vorhandene Ausgabeprovider bleiben Standard **und dauerhafter Rückfallweg**. Ein möglicher CEF-/GPU-Textur-/DMA-BUF-Renderer ist lediglich eine spätere, optionale Forschungs-/Entwicklungsalternative; kein nachgewiesener `vaapivideo`-Vertrag, keine Pflichtpatches und kein aktuell eingeplanter Implementierungsslice. Erst nach Machbarkeit, Messungen und gesonderter Entscheidung aufnehmen. Details: [Architektur – Renderwege](architecture.md#renderwege-nativer-standard-und-möglicher-gpu-pfad-25112026).
- HbbTV bleibt in seinen bisherigen drei Komponenten. Die in VDR-Suite am 23.11.2026 zurückgestellte HbbTV-Extraktion wird nicht neu gestartet.
- Keine neuen Git-Branches, Berechtigungsgates, produktiven API-Routen oder Addon-C++-Loader als Nebeneffekt.
- Kein `make install` auf dem produktiven VDR ohne verifizierten Build, ABI- und Installationsweg.

## Erste Akzeptanz und offener Hardware-Test

**OSD.1** ist als native Home-Ansicht im Quellcode vorhanden und gegen VDR 2.8.3 und 2.8.4 per CI gebaut. **Vollendet** ist die Phase erst nach Bedienprobe am echten VDR mit Fernbedienung und Ausgabeplugin. Bis dahin keine Installationszusage.

Als spätere Regressionen gelten: Rückkehr zum aktiven Kanal, Wechsel zwischen Teletext und HbbTV, VDR-Plugin-Konflikte, OSD-Auflösung, fehlendes Backend, Sessionwechsel, lange Media-Tools-Aufträge und Medienwiedergabe.

## Vergleich zur bestehenden Oberfläche

Das vorhandene VDR-Suite-Webfrontend ist der funktionale Mindestumfang. Bei jedem TV-Feature die Eingaben, Gesamtanzahl/Sortierung, Titel/Metadaten, Paging, Errors, Berechtigungen und reale Aktionen gegenüber dem Webfrontend dokumentieren und testen. Kodi/Plex sind mögliche 10-Foot-UX-Referenzen; eine aktuelle Gegenüberstellung wurde noch nicht erhoben.

## Fortschritt – Native Aufnahmen 2.0

Der Kachelbrowser (Ordner/Genre/Alle), die Tastenbelegung, TVScraper-Genres, direkte Aufnahme-Wiedergabe und die optionale Ausgabeplugin-Videovoransicht sind auf `main` implementiert. CI-Proben gelten nur für Build und Headless-Modell; echte TV-Anzeige, Aufnahmelöschung und Video-Reset müssen am realen Gerät mit Ausgabeplugin getestet werden. Keine neue API v1 und kein `vaapivideo`-Fork.

## Stand – gemeinsame Einstellungen (0.7.0)

Native sechs Bereiche umfassende Einstellungen-Oberfläche ergänzt die Suite-Sidebar; VDR/Plugins verwenden die vorhandenen nativen Setup-Menüs, und das kleine Live-TV-Fenster besitzt eine gemeinsame persistent gespeicherte VDR-Plugin-Option. Suite-Core-/Agent-/Benutzer-Einstellungen bleiben bis zu einem verifizierten lokalen Besitzervertrag im Webfrontend editierbar. Eigene TV-Editoren dafür sind **noch nicht umgesetzt**. Automatische Build-/Navigationsprüfungen ersetzen nicht die spätere echte TV-Abnahme.

## Fortschritt – authentifizierte Suite-Core-Verwaltung (0.8.0)

Die VDR-Suite-Einstellungsseite bietet nun eine echte Human-Browser-Session mit TV-Fernbedienung und erste Backend-/Media-Tools-/Konto-/Device-Mutationen über bestehende revisions- und CSRF-geschützte Core-Endpunkte. Headless HTTP-/Navigationstests und VDR-2.8-CI sind der Source-Nachweis; ein echter TV- und Servermutationstest sowie umfassende Rechte-/Pairing-Editoren fehlen. Keine neue Berechtigungsregel, Core-Datenbank oder Public-v1-Route wurde eingeführt.

## Fortschritt – Suite-Skin und Aufnahme-Info (0.9.0, 24.11.2026)

- `suite_skin.c` implementiert einen optional auswählbaren VDR-`cSkin` für Kanalinfo (OK bei Live-TV) und Replay-Fortschritt (OK während einer Aufnahme), jeweils mit lokaler TVScraper-Fanart, Metadaten und Fortschritt. Er ersetzt kein Ausgabeplugin und wird nicht stillschweigend zur aktiven VDR-Skin erklärt.
- Suite-Home und Aufnahmebrowser öffnen per Info eine großflächige, native Detailseite im freigegebenen Webfrontend-Stil mit Poster, Fanart, Episodendaten, Genres, Laufzeit, Bewertung, Datum und Synopsis. OK/Rot startet dort die VDR-Wiedergabe.
- Über `cReplayControl::GetInfo()` liefern **aus Suite-OSD gestartete Wiedergaben** bei Info diese native Detailansicht. Wiedergabesteuerung, Schnittfunktionen und Player bleiben VDR-eigen. Replay aus fremden Menüeinträgen nutzt weiterhin deren normale VDR-Infoansicht.
- Die verbleibenden `cSkin`-Bereiche (vollständige native Menüs, Lautstärke, Audio und Meldungen) verwenden einstweilen eine vorhandene Skin; OSD.2 ist deshalb noch nicht vollständig. Kein TV-/Remote-Test erfolgt. Quellnachweis: [CI VDR 2.8.3/2.8.4 für Commit 073950e](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/45481258523).

## OSD.2.1 – Native VDR-Standardmenüs (0.9.1)

`suite_menu.c` implementiert `cSkinDisplayMenu` als optisch einheitlichen VDR-Suite-Zwei-Spalten-Renderer. VDR liefert weiterhin die tatsächlichen Einträge, Auswahl, Farbtasten und Aktionen; die Skin übernimmt Darstellung und scrollbarige Texte. Typisierte VDR-Events, Timer, Sender und Aufnahmen bekommen nur bei gültigen VDR-Daten einen Informationsbereich mit optionaler lokaler TVScraper-Fanart. Keine zweite Datenhaltung, API-v1-Abfrage oder neue Menülogik. Der vorherige `DisplayMenu()`-Fallback wird nur bei fehlender TrueColor-OSD-Fläche verwendet. VDR-/Plugin-Menüs mit eigener OSD-Zeichnung werden nicht automatisch umgestaltet.

**Abnahme ausstehend:** Bild- und Fernbedienungstest auf yaVDR, insbesondere editierbare Setup-Tabs, lange EPG-/Aufnahmetexte, Seitenwechsel, Plugin-Menüs, alternative OSD-Provider und korrekte Rückkehr zum TV. Lautstärke, Audiospuren und Statusmeldungen sind weitere separate OSD.2-Schritte.

## OSD.2.2 – Lautstärke, Tonspuren und Meldungen (0.9.2, 25.11.2026)

Der native `suite_skin.c`-Renderer zeichnet jetzt auch VDR-`cSkinDisplayVolume`, `cSkinDisplayTracks` und `cSkinDisplayMessage`: kompakte dunkle Overlays für Lautstärke/Stummschaltung, Audio-/Spurwahl (mit maximal fünf gleichzeitig sichtbaren Spuren) und nach Status/Info/Warnung/Fehler differenzierte Meldungen. Auswahl, Lautstärke, Meldungstext und Einblenddauer bleiben bei VDR bzw. den vorhandenen Plugins; die neue Darstellung fügt keine zusätzliche Menü- oder Fernbedienungslogik hinzu. Wenn eine TrueColor-Fläche für diese Overlays fehlt, wird die vorhandene Skin verwendet. Kein `vaapivideo`-Fork, CEF oder DMA-BUF.

**Offen:** Echte Bedien- und Anzeigeabnahme mit `vaapivideo` und alternativen OSD-Providern, Audio-Track-Längen, Skalierung, Overlay-Überlagerung und zeitgerechtes Ausblenden. Builds und bestehende Headless-Tests sind dafür lediglich Quellcode-Nachweise; ein kompletter OSD.2-Abschluss erfordert die spätere Geräteabnahme.


## Weiterentwicklung nach dem ersten Hardwaretest (25.11.2026)

0.9.5-dev: lokaler Debian-Build und Installation bestätigt; VDR 2.8.3 / VAAPIVideo 1.10.1. Auf Fotos nachgewiesen: Home, Kanalinfo mit Logo/Fanart, EPG, Genre-Normalisierung, native skalierte Live-TV-Vorschau, Aufnahmen und Replay. Nicht abgenommen: vollständige Bedien-/Aktionsparität und Langzeitstabilität. Automatischen Attach nicht wieder einführen.

Die nächste Produktphase ist nicht nur Design. Der Webfrontend-Mindestumfang und die offenen Funktionslücken stehen in [der Funktionsmatrix](webfrontend-parity.md).

| Slice | Ziel |
| --- | --- |
| OSD.8 | Gemeinsame Detaildaten und einheitliche interaktive Details |
| OSD.9 | Mitwirkende/Porträts, Fernbedienungsnavigation, Auswahl |
| OSD.10 | Vorhandene Aufnahme- und EPG-Personensuche, Ergebnisaktionen |
| OSD.11 | Globale Suche mit vorhandener Suite-Suchsemantik |
| OSD.12 | Filmreihen, Serien, Staffeln, Episoden, Zuordnung |
| OSD.13 | Aufnahmebearbeitung, Verschieben, Schnittmarken |
| OSD.14 | Timer/Suchtimer: vollständige Funktions- und Bedienparität |
| OSD.15 | Addons, Bilder und Media Tools |
| OSD.16 | Design, Icons, Artwork, Kontrast und TV-Bedienkomfort |
| OSD.17 | Vollständige Paritäts-/Hardwareabnahme |

OSD.8/9 erster Slice: gemeinsamer Detaildaten-Adapter, native scrollbare Mitwirkenden-Texte, interaktive Mitwirkenden-Seite aus Suite-Aufnahmedetails und Suite-Replay-Info. **Personenauswahl startet noch keine Suche**; das ist OSD.10. Der passive VDR-Skin kann selbst keine neuen Fernbedienungsaktionen besitzen. Weitere native Detail-Einstiege benötigen ein interaktives Menü mit belegter VDR-Ownership. Kein neuer Suchindex.


## OSD.TV – Korrekturroadmap nach der TV-Abnahme vom 26.11.2026

**Priorität vor weiteren neuen Features.** Referenz: installierter Kandidat 0.9.16-dev, Produktcode-Commit [f0e97dc](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/f0e97dc27107aca2a6b7ab524cc40dae86a23131), [CI #219](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/45891450581) erfolgreich (14 Jobs, VDR 2.8.3/2.8.4). Hardwarefeedback: yaVDR, VDR 2.8.3, VAAPIVideo. Das grundsätzliche Cinematic-Layout gefällt dem Maintainer bereits; beibehalten und verbessern, nicht neu erfinden.

Die folgenden Slices konkretisieren die noch offenen Arbeiten aus OSD.8–11, OSD.16 und OSD.17. Status ist das beobachtete Feedback, kein pauschaler Funktionsabschluss. Die Reihenfolge ist die vom Maintainer übernommene Priorisierung der Korrekturen.

| Slice / Priorität | Befund und Ziel | Beobachtbarer Abschluss |
| --- | --- | --- |
| **OSD.TV.1 – Suche (P1, offen)** | Bruce Willis: Webfrontend 11 Aufnahmen, OSD keine (ursprünglich Transportfehler). Im neueren Kandidaten Ewan McGregor mit HTTP 403 trotz Pairing. Tatsächliche Grants für das konkrete Gerät und Backend, exakten Core-Fehler und installierten API-Stand prüfen. Bestehende Rechte `recordings.view` / `epg.view` verwenden; keine zusätzliche Regel. Alle Suchbegriffe, Personen, Filme, Serien und EPG über den gemeinsamen Index; fehlende Personenprojektion und sichere native Aufnahme-ID-Zuordnung mit Core-Owner klären. | Dieselben Eingaben und Backend-Kontexte liefern fachlich gleiche Treffer, Counts, Sortierung und Paging wie Web; echte leere Ergebnisse von Fehlern unterscheiden. Personenliste, Details und native Wiedergabe funktionieren, auch mit Umlauten und anderen Personen. Keine Titelheuristik oder Sonderlösung für einen Schauspieler. |
| **OSD.TV.2 – Home/Public API v1 und SSE (P2, offen)** | `Zuletzt angesehen` meldet fehlenden Public-v1-Lesevertrag. `Filme der letzten 5 Jahre` benötigt den bereits im Core aufbereiteten, nach Erscheinungsdatum gefilterten Bestand statt eines lokalen Vollscans. Übrige Suite-eigene Rails (Historie, Empfehlungen usw.) auf tatsächliche authentifizierte Public-v1-Owner migrieren; lokale VDR-Funktionen bleiben nativ. Bestehender Geräte-SSE-Kanal für recordings ist im Plugin angebunden, reale automatische Aktualisierung und notwendige Historien-/Metadaten-Domänen sind nicht vollständig verifiziert. Fehlende Verträge im Hauptrepo konkret belegen und mit dem zuständigen Owner ergänzen; keine erfundenen Routen oder Berechtigungen. | Home lädt beim Öffnen, nach Anmeldung und Reconnect automatisch; zulässige Kacheln bleiben bei Refresh sichtbar, Fokus/Scrollposition bleiben erhalten. Relevante Aufnahme-/Metadaten-/Historienänderungen aktualisieren die betroffenen Reihen per bestehendem SSE-/Readback-Vertrag, ohne OK, manuelles Neuladen oder Status-Polling. Historie bleibt im vorgesehenen Actor-/Backend-Kontext; keine ungeklärte Vermischung von Geräte- und Benutzerhistorie. |
| **OSD.TV.3 – Performance (P3, offen)** | Erstöffnung und Navigation teilweise langsam. Filmreihe erscheint im TV-Test erst nach sehr langer Wartezeit; lokaler TVScraper-Fallback ist nur Übergang, keine dauerhafte Lösung für Core-Projektionen. Wiederholte Metadaten-/Artwork-Abfragen, synchrone HTTP-Aufrufe und unnötige Redraws untersuchen. | Kalt-/Warmstart, Zeit bis zu sichtbaren Rails und D-Pad-Latenz vor/nach Änderung messen; kein blockierendes Netzwerk im UI-Pfad, keine unnötige Vollbibliotheksabfrage pro Öffnen/Fokuswechsel. Begrenzte Caches, gezielte Invalidierung und nur betroffene Flächen neu zeichnen. Keine unbelegten Laufzeitversprechen. |
| **OSD.TV.4 – Vollbild (P4, offen)** | Schwarzer Außenrand im zuletzt gezeigten Menü ohne Live-TV; Menü soll die verfügbare Bildschirmfläche vollständig nutzen. Tatsächliche OSD-Geometrie, Provider und mögliche Video-/OSD-Ränder unterscheiden. | Menü füllt die nutzbare TV-Fläche; keine abgeschnittenen Inhalte, kein künstlicher schwarzer Rahmen, native Video-Skalierung und Rückkehr unverändert korrekt. Keine ungefragten globalen OSD-/Host-Konfigurationsänderungen. |
| **OSD.TV.5 – Mockup (P5, offen)** | Vor größerer visueller Änderung ein Mockup des tatsächlich vorhandenen Menüs vorlegen: bewährte Anordnung, größere nutzbare Fläche, dunklerer Grundton, stärkere Kachelrahmen. | Maintainer bestätigt die visuelle Vorlage. Kein frei erfundenes neues Layout und keine Behauptung, ein Mockup sei bereits umgesetzt. |
| **OSD.TV.6 – Cinematic-Design (P6, offen)** | Nach Mockup: dunkleres, weniger dominantes Blau; Kachelrahmen ca. 1–2 sichtbare Pixel stärker (auflösungsabhängig); Licht von oben links, Schatten nur nach unten rechts; dezente Relief-/Lichtakzente für räumliche Tiefe statt flacher 2D-Wirkung. Suche, Einstellungen, Aufnahmen und Details konsistent gestalten. | Reale TV-Fotos zeigen die bestätigte Vorlage, Lesbarkeit, klare Fokusmarkierung, gleichmäßige Kachelgrößen, keine überladenen Effekte oder zusätzlichen Menüs; Performance regressionsfrei. |
| **OSD.TV.7 – Metadaten (P7, teilweise)** | Technische Importnamen wie `DE - Rom (2005) (US)` durch echte Metadatentitel ersetzen, Serienname, Staffel/Episode und Episodentitel sinnvoll anordnen. Abgeschnittene Titel, fehlende Poster und inkonsistente Details in Home, Suche, Browser und Sammlungen prüfen. Vorhandene Metadatenquelle verwenden, Originalname nur als Fallback, Pfade und IDs unverändert. | Reale Vergleichstitel aus Web und OSD, konsistente Serien-/Filmdarstellung, sinnvolle Textumbrüche und Artwork-Fallback; exakte Identität bei Öffnen und Wiedergabe. |
| **OSD.TV.8 – Live-TV (P8, verbessert / Regression offen)** | Vorschau zuletzt wieder funktionsfähig, frühere Ausfälle bei Menüwechseln und Probleme mit schwarzen Balken, Video-/Rahmengeometrie und Senderlogo. Keine Verwechslung mit dem separaten Detached-Start. | Vorschau bleibt/reagiert zuverlässig bei Rückkehr zu Home und Aufnahmen; Logo und Rahmen sauber, keine Überlagerung der Zeit/Progressbar, echte Provider-/Senderbalken von Layoutfehlern unterscheiden; Vollbild-TV nach Verlassen. |
| **OSD.TV.9 – Pairing (P9, verbessert / Regression offen)** | Erfolgreiche Kopplung am TV nachgewiesen; vorher widersprüchliche Meldungen bei erneutem Statuscheck. Eindeutig „Erfolgreich gekoppelt“, keine verbleibenden Freigabeaufforderungen nach Abschluss. | Erneutes Öffnen, Verbindung prüfen und Neustart behalten gespeicherte Geräteanmeldung; Widerruf und reale Fehler korrekt melden. Keine neue Kopplungsanfrage oder Loginmaske bei gültiger Anmeldung. |

### Durchführung und Abnahme

- Auf aktuellem `main` von `hotzenplotz5/vdr-plugin-suiteosd` arbeiten. Vor Entwicklung vollständige aktuelle AGENTS.md und relevante Fachverträge lesen. Für erforderliche Core-Arbeiten `hotzenplotz5/vdr-suite` und dessen AGENTS.md/aktuelle Owner prüfen; keine eigenmächtige Branch-/API-/Security-Nebenarbeit.
- OSD.TV.1–3 zuerst zusammenhängend bearbeiten; unabhängige Fehler ohne erneute Beauftragung weiterverfolgen. Mockup als ausdrücklich verlangte Designvorlage vor OSD.TV.6. Bestehende native Funktionen erhalten. Kein zusätzlicher Suchindex, keine parallele Authentifizierung, keine neuen Gates, kein Polling-Ersatz für SSE.
- Headless-/Contract-Tests, echte Integration, VDR-Buildmatrix, CI, Paket und Hardwareabnahme getrennt nachweisen. Vergleich mit Webfrontend und konkrete Runtime-Messwerte dokumentieren. CI allein ist keine TV-Abnahme.
- Ein gemeinsames Update nach den ausführbaren Korrekturen vorbereiten; keinen produktiven VDR automatisch installieren oder neu starten. Lokale Änderungen im yaVDR-Checkout (insbesondere `suite_skin.c`) nicht überschreiben. Nur verifizierten Paketweg verwenden.
- **Außerhalb dieser Korrekturroadmap:** kls' mögliche generische Top-Level-Plugin-Schnittstelle im VDR-Kern und der dauerhafte Attached-Start von VAAPIVideo. Kein eigener VDR-/Ausgabeplugin-Patch und keine automatische Attach-/Keymacro-/MainMenuHooks-Änderung im Rahmen dieser Slices.

## OSD.PERF – Home Performance (27.11.2026)

**Aktuelle systemübergreifende Performance-Parität:** [Teilroadmap Native Performance-Parität (NP.0–NP.6)](roadmap-native-performance-parity.md). Sie verknüpft Home-Rails, Aufnahmen, Videothek, die vorhandenen Web-Cache-Verträge und reale Vergleichsmessungen.

**Nächstes eigenständiges Arbeitspaket; konkretisiert OSD.TV.3.** Geplant, noch nicht umgesetzt. Andere offene Roadmap-Slices bleiben erhalten. Ausgangspunkt: Produktcode [0.9.22-dev / 254ca5e](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/254ca5e0fab2f20727f236a28cd04f60f4c0e7c4), [CI #240](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/45928351597) erfolgreich. Vor Umsetzung aktuellen main und real installierte Version unterscheiden.

### Ziel und nachgewiesene Ursachen

Der Nutzer erwartet bereits vorbereitete Cover und Metadaten beim Öffnen, flüssiges Scrollen und keinen sichtbaren Neuaufbau vorhandener Kacheln. Das bestätigte Vollbild-Design (drei Rails, sechs Poster bei eingeklappter Sidebar, Live-TV-Karussell, Detailpanel, keine Aufnahmedatumszeile auf Postern) bleibt unverändert.

- `MainMenuAction()` erzeugt je Öffnung ein neues `cSuiteHome`; Rail-Projektionen, lokale Poster, öffentliche Poster und Metadaten-Caches sind Mitglieder dieses Objekts. Das Schließen verliert den warmen Arbeitsbestand. Bereits umgesetzt sind LRU, SSE-Readback ohne pauschale Bildlöschung und vier parallele Poster-Worker innerhalb der Menüsitzung.
- `programmePoster()` und `recordingPoster()` führen bei Cache-Miss lokale Scraper-/Bildoperationen im Renderpfad aus; lokale Dateien sind nicht gleichbedeutend mit bereits dekodierten Kacheln.
- Eine öffentliche Aufnahme kann Detail-, Artwork-Manifest- und Binär-GET benötigen; die bestehende Public-v1-Artwork-Route liefert Originalbytes, nicht die optionale Home-Preview-Variante des Webfrontends. HTTP-Client erzeugt je Request einen neuen CURL-Handle. Die relative Bedeutung dieser Kosten muss gemessen werden.
- Quellen: [SuiteOSD](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/blob/254ca5e0fab2f20727f236a28cd04f60f4c0e7c4/suiteosd.c), [HTTP-Client](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/blob/254ca5e0fab2f20727f236a28cd04f60f4c0e7c4/core_admin_client.c), [Artwork-Vertrag](https://github.com/hotzenplotz5/vdr-suite/blob/main/api/public-recording-artwork.md), [Metadatenvertrag](https://github.com/hotzenplotz5/vdr-suite/blob/main/api/public-recording-metadata-detail.md).

| Slice | Geplante Umsetzung | Beobachtbare Abnahme |
| --- | --- | --- |
| OSD.PERF.0 | Messbasis und Owner: monotone Zeitmessung für Menüöffnung, ersten Frame, vollständige sichtbare Rails, D-Pad, HTTP, Scraper, Decode/Resize, Pixmap/Flush; Cache-Hits/Misses, Bytes, Request-Zahl, RSS und Worker-Laufzeit. Kalt-/Warmstart getrennt, bestehende Tests/Diagnostik nutzen. | Reproduzierbares Vorher-Profil oder explizit fehlende Hardware-Messwerte; keine erfundenen Messungen. |
| OSD.PERF.1 | Menüunabhängiger begrenzter RAM-Arbeitscache im bestehenden Plugin-Lebenszyklus, getrennt von OSD-/Pixmap-Ownership. Rail-Projektionen, Identität, zulässige Metadaten und dekodierte Poster wiederverwenden; stabile Schlüssel nach Profil/Backend/Actor/Ressource, Artwork-Identität, Größe und Version. Bestehenden LRU erhalten, Speicherbudget anhand tatsächlicher Pixelkosten dimensionieren. | Menü schließen/öffnen und unverändert zurückscrollen: warme zulässige Kacheln sofort verfügbar, keine wiederholten Binärdownloads oder Dekodierung bei Cache-Hit. Keine alten OSD-Handles/Threads oder kontextfremden Daten. |
| OSD.PERF.2 | Hintergrundvorbereitung im vorhandenen Plugin-Lebenszyklus auch bei geschlossenem Menü; zuerst Startansicht, dann benachbarte Rails und horizontale Kacheln. Vorhandene SSE-/native Änderungsmechanismen und initialen/reconnect Readback verwenden; sichtbare Misses priorisieren, in-flight deduplizieren, begrenzte Worker. Scraper-/Datei-/Decode-Arbeit nur außerhalb des Renderpfads bzw. VDR-Locks soweit ABI/Threadvertrag erlaubt; OSD-Zeichnen beim Owner belassen. | Nach vorbereiteter TV-Phase ist Home warm, keine Netz-/Datei-/Decode-Wartezeit auf der Fernbedienung, keine TV-/Replay-Störung. Sauberer Shutdown, keine unkontrollierte Vorladung der gesamten Bibliothek. |
| OSD.PERF.3 | Kachelgrößen statt Originale: vorhandene Home-Preview-/Thumbnail-Owner im Hauptrepo und lokale TVScraper-Bildvarianten prüfen. Kleine geeignete Bilder wiederverwenden; bestehende Public-v1-Routen/Grants erhalten. Wenn der benötigte Vertrag fehlt, konkret belegen und die notwendige Core-Änderung gesondert mit Maintainer abstimmen. | Weniger übertragene/decodierte Pixel und Bytes, gleiche Cover-Auswahl und Qualität auf TV, kein zweiter Scraper oder Thumbnail-Generator. |
| OSD.PERF.4 | Neustartübergreifender Thumbnail-Arbeitscache: vorhandenen Cache-Owner, Dateiformat, Budget, Versionierung und erlaubte private Cache-Semantik prüfen; bevorzugt wiederverwenden. Nur bei nachgewiesenem Bedarf und nach ausdrücklicher Entscheidung neue Persistenz umsetzen. Keine dauerhafte Speicherung von no-store-Metadaten oder unzulässige Verlängerung von Artwork-Freigaben. | Neustart mit vorhandenem zulässigem Thumbnail-Bestand schneller; korrekte Ersetzung bei Bildänderung, Kontextwechsel/Widerruf, begrenzter Platzbedarf. |
| OSD.PERF.5 | Verbleibende HTTP-Kosten messen; Verbindungen im bestehenden Client sicher wiederverwenden, unnötige Readbacks vermeiden. Kompakte Home-Projektion mit bereits vorhandenen Titel-/Episoden-/Artwork-Referenzen nur falls Messung den Bedarf bestätigt und bestehender Vertrag/Owner es zulässt; neue API-Verträge gesondert abstimmen. | Request-Zahl und Latenz sinken, identische fachliche Projektion, IDs, Sortierung, Paging, Grants und Fehlersemantik. |
| OSD.PERF.6 | Gezielte Render-Optimierung und Abschluss: Wiederverwendung dekodierter Bilder/Kompositionen, keine unnötigen Ganzflächen-Redraws, zusammengefasste Readbacks; vorher/nachher messen und vorhandene VDR-Buildmatrix/Package/TV prüfen. | Keine verschwindenden vorhandenen Cover bei unverändertem SSE-Reconnect, Scrollen oder Stillstand; flüssige Fernbedienung, nachweisbar schnellere Kalt-/Warmöffnung ohne Wiedergaberegression. |

### Mess- und Abnahmeziele

Orientierende Zielwerte, keine bereits erreichten Werte und keine zusätzlichen CI-Gates: warmes Home mit vorbereiteten sichtbaren Kacheln möglichst innerhalb 300 ms, sichtbare Fokusreaktion möglichst innerhalb 100 ms (Animationsdauer separat messen). Kaltstart bis erster Frame und vollständige sichtbare Rails, p50/p95 bei wiederholtem Öffnen und D-Pad, HTTP-Anzahl/Bytes, Dekodierungen und Peak-RSS vorher/nachher dokumentieren; tatsächliche Hardwaregrenzen und Abweichungen transparent ausweisen. Als anfänglichen Budgetrahmen 128–256 MiB für den gesamten Home-Arbeitscache prüfen, nicht pauschal je Cache reservieren; kleinere Systeme und 4K berücksichtigen.

Regressionsfälle: schneller Wechsel zwischen Rails, Rückkehr nach Schließen, VDR-Neustart, identischer Readback, tatsächliche Metadaten-/Coveränderung, fehlendes Artwork, lokale/entfernte Profile, temporärer Core-Ausfall, expliziter Widerruf, Auflösungswechsel, TV-/Replay-Handoff und Shutdown bei laufender Arbeit. Bei no-store-Projektionen und privaten Artwork-Caches vorhandene Verträge einhalten; nicht durch Disk-Cache oder lokale Pfade umgehen.

### Arbeitsgrenzen und Durchführung

Auf aktuellem main des SuiteOSD-Plugins beginnen; AGENTS.md und relevante Fachverträge vollständig lesen. Keine neuen Branches, Berechtigungen, Gates, Hintergrund-Systemdienste, zweite Datenbanken, VDR-Core-/Ausgabeplugin-Patches oder produktive Installation. OSD.PERF.0–2 zuerst zusammenhängend bearbeiten; weitere Slices anhand Messungen im genehmigten Scope fortführen. Eine in der Roadmap aufgeführte Prüfoption ist keine Freigabe für neue API-Routen oder persistente Architektur. Bei einem tatsächlich erforderlichen externen Owner-Wechsel zuerst dessen Regeln/Vertrag prüfen; nur die konkret abstimmungspflichtige Änderung zurückstellen und unabhängige Arbeiten weiterführen. Vorhandenes Design unverändert lassen. CI/Build/Contract/Paket/REAL-VDR getrennt dokumentieren. Roadmap-Fortschritt im selben Arbeitspaket aktualisieren.


### OSD.PERF – first native working-set slice (0.9.23-dev)

Source scope: native poster/title/logo cache owned by the plugin, not the short-lived OSD. Geometry changes and explicit refresh invalidate the native working set. Initial now/next cards and nearby native recordings are prepared from the existing VDR snapshot when the menu is closed; one worker reads/decodes copied paths outside VDR locks, with bounded queued work and main-thread cache publication. Visible misses are prioritized. VDR/TVScraper service calls retain their existing main-thread contract; the remaining service cost and actual idle cadence must be measured. No OSD handle crosses the worker boundary. The native poster pixel working-set target is 32 MiB; other Home raster caches still require combined-budget accounting. Protected Public-v1 rails/detail responses remain menu-owned pending a live context/SSE lifecycle change; do not persist no-store data. The existing private artwork and SSE contracts are unchanged. No API, permission, layout, system service or storage changes.

PERF.0 partial: HOME_PERF log on menu destruction records CPU-side first OSD flush, full draws, flush time/count, key-to-first-flush samples (not physical TV latency), native cache hits/misses, scraper call/time and completed native preparation count, and native artwork/logo allocation. Actual cold/warm TV measurements, full-rail readiness, HTTP/decode timings and peak RSS remain NOT_VERIFIED. PERF.1/2 partial (native working set only); PERF.3–6 remain open. Existing build matrix and focused tests need verification on the new exact code SHA; no package or real-TV acceptance claimed.

PERF.0/5 follow-up: process-wide HTTP request/body-byte/time/new-connection and decoder attempt/time deltas during menu lifetime, plus process peak RSS, are logged separately as HOME_PERF_PROCESS. Request-local curl options are reset after every request, while the individual client retains its connection pool; origin changes discard that pool. No response caching or API changes. Unchanged native poster pixels retain their existing cache entry. Runtime timings and full-rail readiness remain unverified; counters include other SuiteOSD activity in the same process and decode attempts include misses.

PERF.1/4/5 follow-up: private decoded Public-v1 artwork may now survive menu destruction within the actual successful image response's private max-age (capped at the documented 300 seconds). The 32 MiB RAM-only working set is keyed by exact server/device credential digest, backend, recording and pixel geometry; a fresh authorized manifest must confirm the opaque asset before reuse. No raw response, detail or manifest is retained across menus. Explicit denial/missing artwork removes the entry; expiry and geometry reset remove stale data. Non-image requests retain no-store, image requests follow their actual response cache policy. No persistent disk cache, API extension or background public rail owner. Headless tests cover scope/expiry/byte eviction and actual private HTTP policy; TV acceptance remains open.

PERF.2/6 follow-up: closed-menu native prewarm copies only first twelve channels plus the tuned event and selects six newest recording IDs (no full recording description copy in the periodic prime). Settled native focus metadata resolves under the existing VDR thread/lock contract and its fanart decodes on the same bounded preparation worker; the tuned programme is primed while closed. Native focus previews and geometry-only background/frame/glyph rasters survive menu destruction. The frame and composite working sets target 16 MiB each and focus preview count is bounded by output geometry; total process RSS remains a measurement, not an enforced process memory cap. The visible focus/animation design is unchanged. Still open: complete rail-readiness measurement, closed-menu authorized Public-v1 rails under no-store, remaining local logo/detail IO, and real TV timing/continuity.


#### PERF.0–6: bounded private artwork preparation and owner findings

- Initial EPG rail resolution and pixel-card coverage are logged separately from first flush. Missing artwork is a resolved outcome; the pixel count includes logo fallback. This is a software readback, not a measurement of physical TV scan-out. D-pad values are first-flush latency, not display latency.
- Channel logo file lookup/decode moved out of Home rendering. A one-shot, throttled closed-menu pass uses existing New/Movies Public-v1 projections, at most six cards each; the projections are discarded in the worker. Only private-cacheable decoded images are retained; a fresh authorized manifest is still required on display. No periodic HTTP polling, new API, or persistent database. Opening cancels further prewarm requests; an already-running request may complete. Shutdown joins the worker.
- Owner verification against vdr-suite e0169fcba59252fe251795465e607c8d1526bf2b: `api/public-recording-artwork.md` explicitly excludes the Web preview variant. Existing `ArtworkPreviewCache` (`core/media/src/ArtworkPreviewCache.cpp`, `services/artwork/README.md`) persists daemon-owned previews in /var/cache/vdr-suite/artwork-previews (1024 entries / 64 MiB). Reuse through an optional variant on the existing Public-v1 artwork endpoint requires an agreed owner contract, not direct filesystem access or a second generator. TVScraper GetPosterThumb (pinned upstream 2e63f40) uses different image-selection levels from the current GetScraperVideo::getImage; not substituted blindly. No new persistence is needed until owner reuse is evaluated.
- Public no-store rails/details remain menu-owned. Especially Continue/Recent, a device credential is not proof of unchanged playback account binding; the existing binding mutation and event contract do not establish such an identity proof for retained projections. A persistent live projection owner and/or compact projection contract still need owner analysis. Private artwork is not a substitute for that work.
- Raster working-set targets: native posters 32 MiB, private artwork 32 MiB, menu public posters up to 32 MiB, geometry frames and composites 16 MiB each, focus previews approximately 16 MiB, two screen backgrounds plus logos/glyphs/transient allocations. At 1080p backgrounds alone use about 15.8 MiB; at 4K about 63.3 MiB. This is not a strict combined process cap. Measure real RSS, CPU, playback and warm/cold latency before sizing further.
- Integration reference before this slice: CI #245 on 61544ef35b0aa7184eaf0553990744f49d59060c, all 14 jobs passed. Real TV measurements, package install verification and 300/100 ms targets remain open; no production installation performed.


### OSD.PERF – event-driven preparation and canonical recording data (0.9.24-dev)

Native VDR callbacks and state revisions replace scheduled Home priming; snapshots and initial background/frame preparation run off the menu-opening path. Recording/progress SSE subscriptions live with the plugin and reconnect on transport failure. Public recording metadata and artwork for details, browser cards, replay info and focus use the existing exact native-match proof, never a title-only match. The optional Home preview variant falls back to the original on an unsupported older Core (HTTP 400 with successful original read); actual cache headers remain authoritative. No changes to the Core branch, API grants, VDR or output plugin. Remaining: native genre grouping, legacy bootstrap/image_next readiness contracts, real TV timing, package acceptance and combined RSS measurement. Native EPG still uses TVScraper; main Core cannot supply fields only available on the unmerged API branch. No claim of complete polling removal outside Home or complete hardware acceptance.


## OSD-PERF – Native Ergebniszustellung (29.11.2026)

Ausgangsstand `023a179948f45e122b33848213048980dd768850`. Vergleich mit MP3-Fix `56a82c4346417cc2dc0e4df810250da52abd7c45`; dessen native Messung in Run 46253765700 (tatsächlicher HEAD `4f23005a9251c9d4ad75bade3b883888e0ff8573`) belegt die 1000/10-ms-Eingabewartezeit. Die unveränderten VDR-Tags 2.8.3/2.8.4 wählen diese Wartezeit in interface.c über NeedsFastResponse in vdr.c. SuiteOSD nahm native Artwork-Futures im MainThreadHook und öffentliche Rails/Poster/Details im ProcessKey entgegen, ohne dafür FastResponse anzufordern. Mehrere aufeinanderfolgende Wartezyklen sind somit möglich; MP3-Zahlen sind keine SuiteOSD-Messwerte.

Implementiert auf main: bedarfsabhängiger Dispatcher (`36c0cfb1`), asynchrone kalte Home-Geometrie/Snapshot (`89a91042`), native nicht verpflichtende A/B-Testfixture (`d6c72e1d`, SVDRP-Erfolgscode korrigiert in `4750fec8`), Fokus- und Readiness-Korrekturen (`d1d66906`). Keine Änderung der VDR-/WARPy-/SkinDesigner-/ImageNext-Owner, Branch-Strategie oder Autorisierung. Core-main `ba7def12ec9528802866991000c7173c45127014` hat noch keine öffentliche Home-Preview-Variante; PR 563 ist offen. Bestehender Originalbild-Fallback bleibt notwendig.

### Messgrenzen und Reproduktion

`VDR_SUITEOSD_TIMING=baseline|fast` aktiviert monotone Nanosekunden-Tracepunkte. Pro Worker-ID lassen sich submit → worker_start → worker_return → take und HTTP-/Decode-/Scale-Abschnitte trennen. OSD-Initialisierung, Fonts, Zeichnen und Flush sowie initialer aufgelöster Live-/EPG-Bereich werden separat markiert. Kein Trace von Credentials, Titeln oder Pfaden. Ohne Opt-in keine detaillierten Trace-Logs. Der Worker-Return ist eine Näherung unmittelbar vor Future-Readiness. Der native Test misst echte VDR-Eventloop-Zustellung auf einem Speicher-OSD, keine HDMI-/TV-Latenz.

Die optionale Diagnose in der bestehenden VDR-2.8.4-CI baut den echten VDR, lädt das SuiteOSD-Plugin und den Test-OSD-Provider und ruft `python3 tests/native-home-timing.py <VDR-Quellbaum> <Plugin-Libdir> <temporäres-Testverzeichnis> --recordings 1000` auf. Die Fixture erzeugt 1000 native Aufnahmeverzeichnisse und liefert eine simulierte paginierte Core-Bibliothek mit Gesamtzahl 100002, echte PNG-Bilder und verzögerte Antworten. Die simulierte Gesamtzahl ist keine echte 100k-Datenbankmessung. Der erste Testlauf (46258004496) scheiterte am falschen erwarteten SVDRP-Status, nicht am Plugin-Build. Die korrigierten Läufe 46258451490 (HEAD `4750fec80378dda0c63312afc53d487d2eb45a68`) und 46258513856 (HEAD `d1d669060605cae3a6a182f81ec8f718829adeac`) waren jeweils 14/14 erfolgreich, einschließlich der optionalen nativen A/B-Diagnose; die tatsächlichen Joblogs wurden geprüft. Beide Modi benutzen dasselbe jeweilige Plugin-Binary. Gemessene Millisekunden aus Run 46258513856, Job 141332585554:

| Messpunkt | Baseline | Fast |
| --- | ---: | ---: |
| Erster Home-Aufruf, erster Flush | 16.359 | 16.058 |
| Initialer aufgelöster Live-/EPG-Bereich | 15070.262 | 284.337 |
| Wiederöffnung, initial aufgelöst | 7.299 | 7.073 |
| Native Artwork-Dispatch p50 (20) | 1002.573 | 12.557 |
| Poster-Dispatch p50 (6) | 990.853 | 6.199 |
| Rail-Dispatch p50 (2) | 999.488 | 9.139 |
| Hintergrund-Dispatch (1) | 797.437 | 2.281 |
| Poster-Worker p50 (6) | 10.590 | 11.164 |

Run 46258451490 reproduzierte den initialen Bereich mit 15066.728 → 271.803 ms. Die Diagnose navigiert auch während eines gehaltenen HTTP-Reads und schließt das Menü vor Freigabe der Serverantwort. Das belegt die nicht blockierende Menüschließung im Fixture, aber noch keine gemessene Abbruchlatenz des HTTP-Transfers. Native Artwork-Dispatch-Maximum im Fast-Modus: 253.029 ms (weitere Hauptthread-Arbeit bleibt messbar). Die A/B-Baseline ist der normale VDR-Wartezyklus mit ansonsten identischem neuen Code, nicht ein vollständiger Vergleich gegen die alte Produktversion. Fehlendes EPG-/Scraper-Artwork zählt als aufgelöst, nicht als geladenes Bild; die native Fixture verwendet keinen realen TVScraper oder physischen Ausgabeprovider.

Noch offen: native TVScraper-Service-Zeit unter VDR-Lock, verbleibende synchrone Pfade im Standard-Skin und Genre-Browser, bisherige zeitgesteuerte Animationsschleifen (keine neue Sleep-Schleife), vollständige Cold-/Warm-/Offline-Testmatrix, RAM-Budget sowie tatsächliche WARPy-/SkinDesigner-/TV-Ausgabe. Pairing-Bootstrap und ImageNext-Bereitschaft bleiben unverändert erlaubte Sonderfälle. Kein Produktivtest und keine Installation erfolgt.


## OSD.PERF – Folgearbeiten P0–P6 (0.9.27-dev, 29.11.2026)

| Arbeit | Umsetzung / Evidenz |
| --- | --- |
| P0.1 | `877d16615bc8f9fd6c479c4371ffc00716a6a266`: kanonische Genre-Facets und Mitglieder, asynchron, exakter nativer Match; CI [46311329907](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46311329907) erfolgreich. Genre-Mitglieder benötigen gegebenenfalls zusätzliche Detail-Reads für den nativen Nachweis; keine Titelheuristik. |
| P0.2 | `8bfe3c726aaecc2de6ce9ef7d8e06f72750fcfa9`: kanonische Aufnahme-Metadaten und Artwork im nativen Aufnahme-Menü und Replay-Skin; CI [46311909572](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46311909572) erfolgreich. Papillon-Fixture prüft die kanonischen Filmmetadaten, keine persönliche Aufnahmebibliothek. Passive Skins übernehmen Ergebnisse beim vorhandenen Flush. |
| P1 | `65d719ab4fbb141e876e4f3ed469246ca1b28cbc`: EPG-Detailbild-Worker und separate TVScraper-Service-/Lock-Tracepunkte; CI [46312388980](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46312388980) erfolgreich. `6f14e9ee456c40dc72747422b5cd1a5cc49a5281`: lokale passive Skin-Bilddekodierung und Logoauflösung außerhalb des UI-Threads; CI [46313163455](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46313163455). Der gepinnte TVScraper-Service-Vertrag verlangt gültige VDR-Objekte auch für die Methodenaufrufe; kein ungesicherter Service-Aufruf im Worker. Echte TVScraper-Zeit bleibt offen. |
| P2 | `c4f1f5f5b99c8841d525cbfee34ed5846973cf59`: vertikale/horizontale Home-Animationen über monotone Zeit und nativen Dispatch ohne Sleeps; Richtungswechsel und Navigation getestet. CI [46312268069](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46312268069) erfolgreich. |
| P3 | `2354abeba3d32ddd6066a8937d68a3fca6a66e3f`: sichtbare Ergebnisübernahme zusammengefasst; kombinierte Raster-Speicher- und Prozessmessungen; CI [46312679551](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46312679551) erfolgreich. |
| P4 | `809043ad3ec12e6a3fae4096ea566b65085f4ffa`: negative Preview-Fähigkeit bei autorisierter SSE-Hello-Nachricht mit neuer Daemon-Epoche invalidieren. HTTP-Regression prüft alten Core, Epochenwechsel, neue Preview, Cache-Regeln und vorhandene Rechteprüfung. CI [46312853047](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46312853047) erfolgreich. Core-main `b3d6af237e6b45e7fb84369246bfd5ab8fe37ec3` ohne Preview-Vertrag, PR 563 offen (Branch-SHA `524ce30f120aea87cf68a14cdc3f2d3faadabf0d`). Keine Core-Änderung. Echte Preview-Bytes/Qualität noch nicht messbar. |
| P5 | Vorhandene native A/B-Fixture: 1000 VDR-Aufnahmeverzeichnisse, simulierte paginierte Core-Antworten, Richtungswechsel, wiederholtes Öffnen und Schließen bei gehaltener HTTP-Antwort; drei Auflösungen, keine neue verpflichtende CI-Prüfung. Physische Abnahme und vollständige Real-Core-/TV-Matrix offen. |
| P6 | Pluginversion 0.9.27-dev / Debian 0.9.27~dev, README/Changelog/Roadmap aktualisiert. Quellbuilds gegen VDR 2.8.3 und 2.8.4; separate Debian-Paket- und reale Installationsprüfung auf passender ABI noch offen. |

Native A/B-Referenz nach P2 (Run 46312268069, Job 141501125364, 720p): initialer aufgelöster Home-Live/EPG-Bereich 16048,082 → 272,090 ms, erster Flush 13,236 → 13,289 ms, Wiederöffnung 4,064 → 4,674 ms, nativer Artwork-Dispatch p50 1001,299 → 10,848 ms, Maximum 1004,665 → 12,677 ms, Poster-Dispatch p50 995,235 → 3,196 ms. Identisches Binary in beiden Modi. Frühere Fast-Ausreißer um 253 ms traten in diesem Lauf nicht erneut auf, sind damit aber nicht generell ausgeschlossen.

Ressourcenmessung nach P3 (Run 46312679551, Job [141502428435](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46312679551/job/141502428435), Fast, jeweils größte beobachtete Werte):

| OSD | Erfasste Raster-Cache-Kapazität (Bytes) | Prozess-Peak-RSS (KiB) | D-Pad → erster Flush max (µs) |
| --- | ---: | ---: | ---: |
| 1280 × 720 | 12820424 | 57284 | 9910 |
| 1920 × 1080 | 28717620 | 87388 | 22209 |
| 3840 × 2160 | 97781552 | 244548 | 225821 |

Die Rasterkapazität ist die Summe der beim Flush beobachteten relevanten CPU-ARGB-Cache-Kapazitäten, keine vollständige Heap-/GPU-Allokationsmessung und kein global erzwungenes RAM-Limit. Prozess-RSS enthält VDR, Testprovider und transiente Speicherbereiche. Bei 4K bleibt die Software-Reaktionszeit ein Optimierungsbedarf; 100 ms nicht erreicht. Diese Fixture verwendet weder physischen WARPy-/VAAPI-Provider noch echten TVScraper; ein als aufgelöst markiertes fehlendes Bild ist kein geladenes Bild. Die echte Core- und Ausgabeplugin-Abnahme bleibt separat offen. Keine Produktivinstallation.


## OSD.PERF – 4K-Raster und Debian-Paketierung (0.9.28-dev)

- `7dc52d6282ab9455fec75c4168c2ecf3dfc19175`: separable Gauß-Faktoren, exakte Abkürzungen deckender Pixel und Distanzberechnungen. Die vorhandene Artwork-Regression vergleicht vollständige Pixelraster gegen die unveränderte Referenz für beide Sidebarbreiten und fünf Rahmenstile. Run [46314527911](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46314527911) 14/14 erfolgreich einschließlich nativer Timing-Diagnose.
- `9ef50852b8d6d27c32f65b47ae78c33fc3bdc344`: 0.9.28-dev / 0.9.28~dev, nicht verpflichtende Paketdiagnose im vorhandenen VDR-2.8.3-Job. Isolierter Ubuntu-26.04-Container mit signiertem yaVDR-PPA `seahawk1986-hotmail/vdr-2.8.3`, tatsächlich installiertes vdr-dev `2.8.3-0yavdr0~resolute`. Unprivilegierter Paketbau mit `dpkg-buildpackage -b -us -uc` erfolgreich: `vdr-plugin-suiteosd_0.9.28~dev_amd64.deb`, Paketabhängigkeit `vdr-abi-2.8.3-0yavdr`, API-Suffix 14, `SUITEOSD_PACKAGE=PASS`. Run [46314639472](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46314639472) 14/14 grün, [Paketjob 141508624024](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46314639472/job/141508624024). Kein Installationsnachweis; temporäres Paket nicht veröffentlicht.
- `dc92b3abdf097fc0a7b03543507505eb0793b694`: erweiterte native Fixture (Genre-Tab, kanonische Mitgliedschaft, exakter nativer Nachweis, bewusst falscher gleichnamiger Treffer, Aufnahme-Detail und beide Artwork-Bilder). D-Pad-Zeit enthält nun auch das Fertigstellen einer zuvor unterbrochenen Animation; zusätzliche Prep-/HTTP-Traceauswertung, keine neue periodische Datenabfrage. Run [46314941702](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46314941702), zum Dokumentationszeitpunkt nicht vollständig verifiziert.
- `99f59e5fc1e6b2170bcc45aeb9305a4d6bfc0055`: belegte 4K-Cache-Misses (209 Rahmenberechnungen vs. 11 bei 1080p, Run 46314527911). Daher Geometrie-Framecache bei >1080p 32 statt 16 MiB, unverändertes Budget bei 720/1080p; identische Hintergrundpixel außerhalb der Sidebar-Differenzfläche wiederverwenden; Fanart-Komposition und Panel nicht doppelt zeichnen. Pixelvergleich auch für wiederverwendete Hintergrundflächen. Run [46315174057](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46315174057), zum Dokumentationszeitpunkt nicht vollständig verifiziert.

Vorher/Nachher aus den tatsächlichen nativen Joblogs, Fast-Modus, unterschiedliche CI-Läufe, gleiche Testauflösungen, alte D-Pad-Messdefinition (ohne Aufwand für bereits unterbrochene Animation):

| Messpunkt (ms) | 48eea703 / Run 46313307873 | 7dc52d62 / Run 46314527911 | 9ef50852 / Run 46314639472 |
| --- | ---: | ---: | ---: |
| 720p max D-Pad → Flush | 11.271 | 6.995 | — |
| 1080p max D-Pad → Flush | 24.084 | 14.954 | — |
| 4K max D-Pad → Flush | 243.567 | 82.907 | 69.375 |
| 4K warm Home aufgelöst | 264.283 | 86.462 | 72.654 |
| 4K kaltes Home aufgelöst | 2883.419 | 1748.571 | 1584.146 |
| 4K Hintergrund-Worker | 1709.854 | 687.353 | 534.251 |
| 4K Peak RSS (KiB) | 242436 | 244260 | 244496 |

Quellen: Jobs [141504404702](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46313307873/job/141504404702), [141508270350](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46314527911/job/141508270350), [141508624098](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46314639472/job/141508624098). Kein isolierter CPU-Mikrobenchmark, keine physische HDMI-Latenz; CI-Runner-Streuung bleibt möglich. Die neue Messdefinition darf nicht unqualifiziert mit den älteren Zahlen verglichen werden. 100-ms-Ziel unter der erweiterten Definition und Speicherwirkung des größeren Framecaches noch offen, ebenso vollständige physische WARPy-/SkinDesigner-/TV-Abnahme, echter TVScraper und tatsächliche Core-Preview-Bytes. Keine Änderung am VDR-Core, Core-Repo, Ausgabeplugin oder AGENTS.md, keine Produktivinstallation.


### Verifizierter Zwischenstand und nächste Messung (30.11.2026)

Run [46358990793](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46358990793), HEAD `ef0a7946fed24e02208076476d955d21380c0425`, 14/14 Jobs erfolgreich. Tatsächliche native Diagnose [141649597315](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46358990793/job/141649597315) vollständig durchgelaufen: Genre-Tab über die Suite-Seitenleiste, exakter nativer Identitätsnachweis, falscher gleichnamiger Treffer verworfen, Detail und beide Artwork-Bilder. Frühere grüne Gesamtstatus konnten den fehlgeschlagenen optionalen Direktmenü-Test verdecken; diese Diagnose benutzt den tatsächlichen Suite-Menüpfad.

| Auflösung (Fast) | D-Pad p50 (ms) | p95 (ms) | max (ms) | Raster-Cache Peak (Bytes) | Prozess-Peak-RSS (KiB) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1280 × 720 | 2.128 | 7.620 | 7.620 | 15084812 | 60964 |
| 1920 × 1080 | 3.598 | 15.683 | 15.683 | 28717620 | 88652 |
| 3840 × 2160 | 16.121 | 61.499 | 61.499 | 113379108 | 243764 |

11 D-Pad-Samples bei 1080p und 4K, 17 bei 720p (zusätzlicher Genre-/Detailpfad). Messung enthält die Kosten einer unterbrochenen Animation; p95 und Maximum fallen bei dieser kleinen Stichprobe zusammen. 4K warm aufgelöst 62,781 ms, kalt aufgelöst 536,226 ms, vertikale Animationsvorbereitung maximal 61,487 ms. 100-ms-Ziel für D-Pad in dieser Fixture erreicht, nicht physische HDMI-Latenz.

Paketjob [141649597345](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46358990793/job/141649597345): `SUITEOSD_PACKAGE=PASS api=14` und `SUITEOSD_PACKAGE_LOAD=PASS api=14`; Installation und Laden in isoliertem Ubuntu-26.04-Container mit passendem yaVDR 2.8.3, keine Service-Starts und keine Produktivinstallation. Kein veröffentlichter Binärkandidat.

Weitere Änderungen (Nachmessung noch offen):

- `0ffa1ff2233ed25f8f47f5f284e61520d7ab7f09`: Hintergrund-Crops direkt in native cImage-Puffer, identische Randzeile innerhalb einer Animation wiederverwendet, keine zusätzliche dauerhafte Rasterallokation; separate Prep-/Settle-Zeiten. [46372147517](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46372147517).
- `d51e137afa267e20e4a23bf017857af5f4eae6f9`: native Fixture für simulierte Metadatenkorrektur mit SSE-Update, HTTP 503 und native Ersatzdaten, Rückkehr zum Genre, Reconnect mit neuer Daemon-Epoche und erneuter kanonischer Readback. [46372285521](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/46372285521). Kein tatsächlicher Netzwerkausfall, keine persönliche Bibliothek, keine physische Pixelabnahme.

Core-PR 563 zum Prüfzeitpunkt offen, Head `5bed999e1bde5449efdc463dc70afea6a843de6c`. Kein Core-Write. Reale Preview-Bytes/Qualität, TVScraper-, Ausgabeplugin- und physische TV-Abnahme bleiben offen.

## 0.9.29-dev – Fehlerkorrekturen nach Hardwaremeldung (30.11.2026)

- BUG.1/2: Poster-Scheduler nach jeder Completion fortsetzen; negative Logo-Ersatzbilder nach nativem Änderungsereignis erneut auflösen. Bestehende native Diagnose um fünf unterschiedliche sichtbare Poster und einen HTTP-503-Bildfehler erweitern. Der Testnachweis muss aus dem tatsächlichen Joblog kommen.
- BUG.3/4: Senderbadge im Poster, zentriertes Logo ohne Poster, native EPG-Kartenaktionen mit getrenntem OK-Fokus und Timerbestätigung. Vorhandene Timer aus VDR-Lesedaten; unmittelbare Rückmeldung aus nativer Timeranlage, keine Suite-HTTP-Timer.
- BUG.5: Historischer nativer 720p-Fast-Job 141693002183 in Run 46372699006 meldete 4561 HTTP-Requests. Die Fixture wiederholt Suchtreffer trotz geänderter Offsets; die kanonische Identitätsauflösung hatte keine Fortschrittsprüfung und konnte dieselben Details bis zur Offsetgrenze 1000000 wiederholt lesen. Jetzt Deduplizierung pro Auflösung, Abbruch bei fehlendem Fortschritt (auch Genre), sowie Abbruch der kanonischen Suche bei HTTP 503/Transportausfall. Die vorhandene optionale Diagnose prüft die Suchanfragezahl. Ursache der sporadischen realen Hänger weiterhin nicht nachgewiesen; TVScraper-Serviceaufruf unter VDR-Objektlocks, Ausgabepfad und echte SSE-/HTTP-Last separat untersuchen.
- BUG.6: typisierter FILE-Deleter und libcurl-Protokolloption mit Versionsfallback. Neuer Quell-/Debian-Versionsstand 0.9.29-dev / 0.9.29~dev. CI, optionaler Diagnosejob, passende Paket-ABI und Hardwarefreigabe gesondert prüfen.

## BUG.5 – Menüübergreifende Stall-Diagnose (30.11.2026)

- Ausgangs-HEAD `8deeea97e8c6432259c29da1e0902c6f113be268`. `MainThreadHook -> NativeHomeCache::tick -> launch` ruft TVScraper auch bei geschlossenem Home synchron unter Channel-/Schedule-Lesesperren auf. Weitere synchrone Servicepfade: Timeline-Artwork, ChannelInfo, native Event-Vorschau und Eventdetails. Die Service-ABI und Ursache des Hardware-Stalls sind noch nicht verifiziert; keine blinde Verlagerung von VDR-Pointern auf Worker.
- Immer aktive, schwellenbasierte monotone Journalmessung: `SUITEOSD_SLOW_KEY/RENDER/FLUSH/LOCK/SERVICE/WORKER/MENU/HTTP/DECODE/SNAPSHOT`, nur feste Stage-Namen, Dauer, prozesslokaler Thread-Token und bestehende Dispatch-ID. UI/Locks/Services ab 50 ms, Decode ab 200 ms, Worker/HTTP ab 1000 ms. Lock-Akquisition und geschützter Codebereich werden separat gemessen. Keine Statusabfragen, kein Watchdog, keine Zugangsdaten im Log; die vorhandenen opt-in HOME_TRACE-Tests bleiben erhalten.
- Der Aufnahmebrowser verwendet beim Öffnen den vorhandenen vorbereiteten nativen Snapshot statt einer synchronen vollständigen EPG-/Recording-Abfrage; neuere Revisionen werden über den bestehenden nativen Readback übernommen. Expliziter Refresh und Löschpfad sind noch zu untersuchen. Setup verwendet weiterhin ein menügebundenes async-Future; Pairing-Mutationslebenszyklus separat prüfen.
- Bestehende optionale native Diagnose misst echte D-Pad-Flush- und Menüschlusslatenz bei vom Fixture zurückgehaltener HTTP-Antwort. CI, Paket, Hardware, SuiteBridge-Korrelation und vollständige BUG.5-Abnahme noch NOT_VERIFIED. Keine Versionsanhebung vor der Abnahme.


## API-v1-Finalisierung / Home-Parität (07.12.2026)

Basis: Core main `79c7f859bea5a26cb6519754204283b3579dfa51`; SuiteOSD main vor diesem Slice `591e2821f82e58b9dbdfda6a7c9425cccfe7e113`. Ziel des Maintainers: vollständige Funktionen, Web-Reihenfolge und vollständige verfügbare Cover bei vergleichbaren Ladezeiten; TV-gerechte native Darstellung, keine zweite Metadatenquelle.

- Compact Recording cards: `preferredArtworkId`, `cardMetadata` und vorhandene Beschreibung aus dem bestehenden Public-v1-Readback übernehmen; bei vorhandener Artwork-ID kein pro-Kachel-Detail- oder Manifest-GET, Bild direkt über den bestehenden authentifizierten Recording-Artwork-Endpunkt. Native Wiedergabe/Details weiterhin exakt beim Öffnen auflösen. Credential-scoped private Pixels gemäß vorhandener Cache-Control; keine neuen Gates, keine neuen Polls.
- Details: Portrait-/Landscape-IDs aus `metadata.images` und `metadata.preferredArtwork` übernehmen, manuelle Posterpräferenz erhalten; keine externen URLs oder nativen Bildpfade. Bestehende Manifest-Abfrage nur wenn der Detailvertrag keine entsprechende ID enthält. Ordnercover über den bereits vorhandenen Core-`representativeRecording`-Vertrag.
- Reihenfolge der bestehenden Rails korrigiert: Weiterschauen vor Neu aufgenommen, zufälliges Genre unmittelbar danach; eigene Serien-/Staffel-/Episodenreihe und weitere Web-Home-Bereiche, Personenbilder, Ladezeitparität, Detaildesign, echte Metadatenvollständigkeit und VDR-2.8.4-Abnahme bleiben offen.
- Bestehende HTTP-/Navigations- und native Timing-Fixtures an den finalen Vertrag angepasst. Kein neues CI-Gate. CI, Paket und REAL-VDR/TV für diesen Kandidaten noch NOT_VERIFIED; keine Versionsanhebung.

- Folgeslice: `metadata.people[].image` als opake Artwork-ID übernehmen; sichtbare Mitwirkendenportraits im Aufnahme-Detailowner nacheinander asynchron laden, vorhandenen begrenzten Pixelcache nutzen und alte Readbacks bei Auswahl/Revision verwerfen. Keine URL-/Pfadheuristik, keine erneute Auflösung bei fehlendem Bild bis zur bestehenden Invalidierung. Replay-Info-Portraits und native Skin-Portraits sind davon nicht vollständig abgedeckt. Bestehende HTTP- und native Timing-Fixtures erweitert; CI/Hardware noch nicht nachgewiesen.

- Portrait-Worker: Run 47796357513 scheiterte in beiden VDR-Builds an gemischter `auto`-Typableitung (char* / std::string). Korrigiert in `fa88eaa7c0fc3730edcce2b667e91c4f772e1148` (Run 47800913740).
- Maintainer 07.12.: linke einklappbare Sidebar ausdrücklich erhalten (Designvertrag aktualisiert). Serien-Rail zwischen Empfehlung und Genres mit vorhandenen Public-v1-Genre-Members (`series`, Seiten bis 100), kanonischem `sg1_`-Gruppenschlüssel, Staffel-/Episodenfeldern und manuellen Hierarchie-Overrides. Separater einzelner abbrechbarer Readworker neben vorhandener Rail-Queue; kein erneuter HTTP-Abruf beim Öffnen einer Serie/Staffel, vorhandener Poster-Scheduler und Aufnahmedetail/Wiedergabe. SSE-Readback aktualisiert auch offene Serien-/Staffelansichten. Unit/HTTP- und native Timing-Fixtures erweitert. Cover-Overrides aus der Web-Settings-Route, vollständige Titel-/Locale-Fallbackparität, Musik/Bilder und reale TV-/Performanceabnahme bleiben offen; keine neue API, keine parallele Metadatenquelle, kein neues Gate. CI für diesen Kandidaten NOT_VERIFIED.

- Finaler Artwork-Transport: Core main `79c7f85` akzeptiert `variant=home` bereits explizit in `PublicApiRuntime::tryHandleBrowseReadGet`. Legacy-400-Retry und daemon-epoch-Capability-Merker im OSD entfernt, HTTP-Fixture prüft einen echten 400 ohne automatischen zweiten GET. Der Router liefert validierte Originalbytes an den vorhandenen HTTP-Artwork-Owner, der laut `api/public-recording-artwork.md` und `services/artwork/README.md` denselben persistenten Home-Preview-Cache wie das Web nutzt (400 × 600, bis 256 KiB bei erfolgreicher Konvertierung; Originalbytes bei kleinen Bildern/Fehler/Contention möglich). Unscoped Device-Previews sind `no-store`; reale Preview-Größen/Transferzeiten und manuelle Seriencover bleiben zu verifizieren. Keine zweite OSD-Metadatenquelle. Native und HTTP-Fixtures aktualisiert; CI noch NOT_VERIFIED.

- Home-Parität Folge: `home-recently-watched.js::positionBeforeSeries` setzt die Filme der letzten fünf Jahre unmittelbar vor Serien. Native Reihenfolge entsprechend korrigiert (Empfehlung → Filme → Serien → Genres → Ordner). Bestehende Navigation/Sidebar unverändert. Normaler Rail-Readworker priorisiert explizit geöffnete Sammlung, Fokus und sichtbare Reihen vor Lookahead; die beiden nachfolgenden Rails werden einmalig im geöffneten Home vorbereitet, ohne zusätzliche Polls. Poster-Readback merkt die tatsächlich angefragte Artwork-ID getrennt von der ausgelieferten ID, damit ein neuer Compact-Card-Readback nach SSE eine alte Anfrage nicht versehentlich als aktuell betrachtet; fehlgeschlagene Versuche derselben ID werden nicht zyklisch erneut gestartet. Native Remote-Fixture an Reihenfolge angepasst. Reale Ladezeit-/Cover-Parität bleibt offen; CI NOT_VERIFIED.

- Home-Verzeichnisse: vorhandene Genre-Facets vollständig in 30er Seiten lesen, leere Facets auslassen und Core-`displayOrder` übernehmen; Empfehlung aus dem gesamten kanonischen Facetbestand, bei verschwundener Genre-ID neu auswählen. Root-Folder-Readback in 100er Public-v1-Seiten, deduplizierte Recording-Leaves unter einer Hauptverzeichnis-Kachel wie Web `renderFolderRail`, vorhandene Folder-IDs/Cover unverändert. Root-Kachel öffnet vorhandene Liste ohne weiteren HTTP-Read; SSE aktualisiert sie wie Serien. Mehrseitige Root-Abfrage nutzt vorhandenen Bulk-Worker neben Normal-Rails. Bestehende HTTP-/native Remote-Fixtures erweitert; CI NOT_VERIFIED. Inline-Random-Folder, manuelle Seriencover und Medien-Home-Rails verbleiben offen.

- Home-Readback-Korrektur: je Aufnahme/Revision bereits versuchte explizite Artwork-IDs merken; History ohne ID verwendet vorhandene kanonische Pixel, während alte Rails auf SSE-Readback warten keine unnötige erneute Bildabfrage. Keine Wiederholung derselben fehlerhaften ID in einem unveränderten Readback. Verzeichnis-Paging bricht bei vollständig wiederholter Seite ab und behält vorherigen gültigen Zustand; HTTP-Regression prüft zwei identische Seiten trotz `hasMore`. CI NOT_VERIFIED.

- Historische Umfangskorrektur (Maintainer 07.12.2026; durch HOME.MEDIA am 10.12.2026 hinsichtlich Home-Rails abgelöst): Musik- und Bilder-Rails entfallen aus der SuiteOSD-Home-Roadmap, nicht aus Webfrontend oder Addons. Musik als zusätzlicher Sidebar-Eintrag startet natives `mp3` (`hotzenplotz5/vdr-plugin-mp3`, `master`, `mp3.c::cPluginMp3::MainMenuAction`); Bilder behalten bestehenden `image_next`-Service-/Galeriepfad. Beide Glyph-Pfade, Sidebar-Geometrie und Navigation angepasst; keine neuen API-Zugriffe, Polls, Berechtigungen oder Player. Bestehende Navigation-/Artwork-Tests erweitert. CI und reale Plugin-Menüübergabe noch NOT_VERIFIED. Die zuvor als offen genannten Musik-/Bilder-Rails sind damit bewusst aus dem Scope genommen.

- API-v1-Detailprojektion: persistiertes `metadata.state` und optionales `settled` unterscheiden noch nicht abschließend ermittelte Daten von fehlenden/teilweisen Metadaten; Ladeplatzhalter und leere Cast-Liste entsprechend beschriften. Aktueller kanonischer Detailtitel vor älterem Compact-Card-Titel; Aufnahmedauer nur bei `durationKnown`, Erstsendungsdatum als Jahresfallback, Originaltitel/Tagline als sekundäre Zeile, deutsche Anzeige häufiger Cast-Rollen ohne Änderung der Identität. Cast-Fokus nach verkürztem Readback begrenzen; UTF-8-sichere Textkürzung. Keine neue Abfrage. HTTP-/Modelltests erweitert, CI NOT_VERIFIED. Seriencover-Vertragslücke präzisiert: Web `loadSeriesCoverSettings` nutzt `/api/backends/{backendId}/settings/series-artwork`, `publicGroupKey`/`seriesCoverGroupKeys` sind nur Zuordnungsaliase. Public-v1 Recording-Artwork-Vertrag enthält keine Gruppen-Cover-Referenz für diese manuelle Auswahl; noch beim Core-Owner zu ergänzen, keine private Browserroute in SuiteOSD.

- Detail-Performance: interaktiver Aufnahme-Detailowner übernimmt das kanonische Detail und Cast sofort nach dem autoritativen GET, statt auf beide seriellen Binärabrufe zu warten. Separater einzelner asynchroner Artwork-Readback nutzt dieselben exakten IDs und den gemeinsamen bisherigen Bildtransport, keine zweite Detailabfrage. Readbacks an native Datei, öffentliche Aufnahme-ID und Generation gebunden, Widerruf entfernt kanonische Daten wie bisher, Future beim Menüschluss an vorhandenen Reaper übergeben. Replay-/Skin-Leser nutzen weiter den gemeinsamen kombinierten Reader. Native Timing-Fixture hält Originalbildantwort zurück und verlangt tatsächlich ausgegebenen Titel vor Freigabe. CI und reale TV-Latenz noch NOT_VERIFIED.

- Detail-Layout: reservierter Posterplatz in der interaktiven Detailansicht hält Titel/Metadaten während Ladezustand, erfolgreichem Artwork-Readback und fehlendem Poster an gleicher Position. Test-OSD prüft zusätzlich die reale Titel-X-Koordinate; gehaltene Bildantwort darf den Titelflush nicht blockieren. Passive Skin/Replay behalten die vorhandene Darstellung. CI und echte TV-Abnahme noch NOT_VERIFIED.


### Reale yaVDR-Artwork-Regression (07.12.2026)

- TV-Test auf SuiteOSD `7d99deac`, VDR 2.8.4 / ABI 14: HTTP 200 mit vollständigen JPEG-Bytes, aber leere Pixel im laufenden Dienst (isolierter C++-Test erfolgreich). Lokaler Testfix mit libjpeg-Speicherquelle stellt Poster und Fanart wieder dar. JPEG-Datei- und HTTP-Pfad teilen jetzt den vorhandenen libjpeg-Decoder mit begrenzter Ausgabe; Regressionen für abgeschnittene JPEGs und parallele Dekodierung. PNG/WebP, Core und Webfrontend unverändert.
- Reale Ladezeit weiterhin offen: vier Artwork-Requests am 5-s-Timeout; separater warmer Test mit sechs Bildern und vier parallelen Requests 173 ms insgesamt, Preview-Queue ca. 0,06 ms. Kein Nachweis der intermittierenden HTTP-Ursache. Sichtbare fehlende Poster erhalten nach einem Transport-/Gatewayfehler genau einen erneuten Versuch, nach neuen sichtbaren Misses und vor angrenzender Vorbereitung; keine periodische Abfrage oder Wiederholung bei 401/403/404/503. Geschlossenes Prewarming endet nach erster erfolgreicher nicht cachebarer Preview für das aktuelle Geräteprofil; bei Profilwechsel wird erneut geprüft. Kein no-store-Cache über Menügrenzen, keine neuen Rechte oder API-Routen. CI, Paket und TV-Ladezeit des integrierten Kandidaten NOT_VERIFIED.

- TV-Rückmeldung zu `c321179`, yaVDR/VDR 2.8.4: Cover kommen sehr schnell; lokaler Paketbau und zwölf Testgruppen erfolgreich. Menüöffnen 77–97 ms, D-Pad-Mittel 23,3 ms (180 Samples), max 85 ms; zwei Artwork-Ausreißer ca. 1,2 s. Erste lange Sitzung: 278 HTTP-Aufrufe, 278 neue Verbindungen, 318 Full-Draws, 177 Dekodierungen mit durchschnittlich 4,1 ms. Nicht als initiale Home-Ladezeit oder kausaler Nachweis für Connection-Reuse interpretieren. Priorisiere fokussierte sichtbare Rail und Kachel vor den übrigen sichtbaren Misses; keine zusätzlichen Requests, keine neue Sperre und keine Änderung der Cache-/SSE-Verträge. Bestehende Navigationstests prüfen die Reihenfolge. Zusätzliche feste, datensparsame Messwerte bei Menüschluss (Bild-/API-HTTP, Poster-Submits, Retrys, gültige und verworfene Readbacks, erste gültige Übernahme ab erstem Submit, erfasste Rasterbytes) und bei langsamen HTTP-Aufrufen (Connect/TTFB/Status/CURL-Code). Der erste gültige Readback ist keine physische TV-Flush-Messung, die HTTP-Differenzen sind prozessweit wie die bisherigen Zähler. Compilerwarnung des JPEG-FILE-Deleters korrigiert. CI, Hardware und messbarer Gewinn dieses Slices noch NOT_VERIFIED.

### OSD.16 – lokale native Wiedergabehistorie

Quellstand Core 7ad53862a30919036c517a10e7a71b748b2be58a:
Der bereits gestartete native VDR-Replay aus Home, Suche und Aufnahmenbrowser
liest im Worker die exakt zugeordnete Public-Aufnahme und beide Revisionen.
Beim Beenden wird nur die unmittelbar gemessene positive Position mit
passender Geräte-/Backend-Identität via lokalem SuiteBridge-Service bestätigt
und einmalig über den bestehenden Progress-POST gemeldet. Keine HTTP-I/O im
VDR-Control-Thread, keine zusätzliche MediaSession, kein Retry nach 409 oder
unklarem Ergebnis. Ein nicht rechtzeitig verfügbarer Baseline-Read oder ein
Profilwechsel verhindert nur die Suite-Historienmeldung, nicht Replay. Das
Core-SSE liefert den bestehenden History-Readback. Automatisches EOF bzw.
Remote-Agent-Transport sind nicht als abgenommen ausgewiesen. Reale
VDR-/TV-Abnahme und neuer Build/CI noch separat.

VDR 2.8.4 `menu.c` (cReplayControl::ProcessKey) dispatches active time search
before the stop-key switch. A Stop/Back/Blue key therefore only supplies a
pre-dispatch sample; the native terminal result osEnd/osRecordings confirms
when to write it. Inactive replay is sampled before the base callback, if
available, without claiming verified EOF or substituting an old sample.

### OSD.16 – konservativer Abschluss am tatsächlich erreichten letzten Frame

Core 2c9e85530da73e2918376019b9027e024aa2ae32 und SuiteOSD: VDR 2.8.4
`dvbplayer.c` (GetFrameNumber, GetReplayMode, Action), `menu.c`
(ProcessKey: inactive -> osRecordings) und `recording.c`
(GetRecordingTimerId) sind die nativen Referenzen. Nur eine aktuelle
exakte letzte Frameposition beim inaktiven Replay, kNone, normalem
Vorwärtsmodus, bestätigtem osRecordings und ohne lokalen RecordControl
oder VDR-Timerdatei ergibt eine terminale Meldung mit position=duration.
Normale Stop-Taste, Zeitsuche, Trickmode, laufende Aufnahme und fehlender
Frame bleiben Teilfortschritt bzw. unbekannt; kein Prozent-/Sekundenschwellwert.
Der Core prüft weiterhin den einmaligen exakten SuiteBridge-Nachweis und
beide Revisionen, speichert bei Abschluss atomar Resume=0 und RecentlyWatched
completed=true. Kein separater EOF-Callback im VDR behauptet: falls der
Ausgabeprovider die letzte Frameposition nicht mehr liefert, wird kein
Abschluss erfunden. Unit-/HTTP-Fixture ergänzt; reale TV-Abnahme offen.

### OSD.16/17 – gemeinsame Resolute-Testpakete (08.12.2026)

Vorheriger Produktstand: SuiteOSD 105bb25d496a13f5ccf1eb6f1b41ee7616ae59f5, [CI #354](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48133776233) 14/14; realer Paketbau und Plugin-Load im isolierten Resolute-VDR 2.8.4 mit API 14 laut Joblog erfolgreich. Das Paket wurde bisher nicht aufbewahrt. Der bestehende Workflow bewahrt nun das bereits erfolgreich gebaute und geladene unsigned .deb mit Commit-Identität und SHA256SUMS auf (kein zusätzlicher Pflichtjob, kein PPA-Upload).

Passender Core-Kandidat cc6b854f08ed97b777c2f055933fc3da2e0a2859 (enthält 2c9e855; bestehender Paketworkflow mit Herkunfts-/Prüfsummennachweis). Für Resolute/2.8.4: Daemon und optional vorhandener Backend-Agent aus dem vollständigen Resolute-Artefakt (gebaut mit 2.8.3-dev, ohne VDR-ABI-Paketabhängigkeit); **ausschließlich** SuiteBridge aus dem separaten 2.8.4-Plugin-Artefakt desselben Core-Commits; niemals die 2.8.3-SuiteBridge aus dem Vollartefakt auswählen. SuiteOSD aus dem 2.8.4-Artefakt dieser Workflow-Ausführung. Paketversionen unverändert, daher exakte SHA/Checksumme statt Versionsnummer zur Unterscheidung. Erst Artifacts/Build-Log prüfen. Keine PPA-Freigabe, keine automatische Installation und keine Änderung bestehender Host-Schutzmechanismen. Tatsächlicher Installationsweg hängt von vorhandener Paket-/manueller Herkunft und Host-Inventar ab. OSD.16/17 REAL-VDR/TV bleibt offen.


### HISTORY.3 – persönliche Home-Projektion und SSE-Resync

Die vorhandene Device-SSE-Verbindung wird vom Core bei erfolgreicher
Geräte-Kontobindung geschlossen. SuiteOSD invalidiert auf Profilwechsel
oder Verbindungsverlust beide History-Rails samt ausstehenden Reads und
bereits geöffneten History-Details. Die bestehende hello-/Readback-Logik
liest den aktuellen Actor erneut, ohne neuen Poller. Routine-Ablauf oder
Transportausfall kann eine kurze History-Neuladung auslösen; Katalog,
Artwork und native Wiedergabe bleiben davon unabhängig. Eine fehlende
Geräteanmeldung verwendet nicht mehr die globale VDR-Resume-Datei als
persönliche Historie. Fehler beim History-Read erhalten keine alte
persönliche Projektion. Continue übernimmt die bestätigte Position auch
in der paginierten History-Ansicht; Recent startet ohne globale fremde
Resume-Position. Regression der Fehler-/History-Klassifikation ergänzt;
reale Konto-Umschaltung, TV-Redraw und Replay-Abnahme offen.


### HISTORY – native Wiedergabe ohne Benutzerbindung

Die bisher entfernte native Resume-Projektion ist wieder verfügbar und
explizit als lokal markiert. Kein Core-/Benutzerkonto für die lokale
VDR-Wiedergabe nötig. Bei bestätigter Gerätehistorie verwendet Continue
die vorhandene VDR-Resume-Datei; eine bestätigte gemeinsame Account-Historie
bleibt dagegen maßgeblich, auch wenn sie leer ist. Bei älteren Core-Versionen
oder nicht erreichbarem Core ist die vorhandene native Resume-Projektion
separat erkennbar. Lokale Cards verändern beim normalen Fortsetzen nicht
die native Frame-Position. Native Wiedergabe-Ende invalidiert die Home-Rails
über den bestehenden VDR-Statuscallback. Ohne Core ist nur die letzte
lokal fortsetzbare Aufnahme als Recent belegbar; keine vollständige
Recent-Historie und keine erfundene Abschlussbeobachtung. Keine neue
Datenbank und keine Übertragung lokaler Resume-Dateien in ein Benutzerkonto.

### HISTORY – native VDR-Replay-Lifecycle

Der bestehende VDR-Statusmonitor erfasst jetzt auch Standard-VDR-Aufnahmewiedergaben.
VDR 2.8.4 menu.c: Replaying(true) im cReplayControl-Konstruktor und Replaying(false)
vor dem Löschen des Players in Stop(). Die Zuordnung erfolgt nach Control-Identität,
nicht über LastReplayed (das beim Wechsel bereits die nächste Aufnahme bezeichnen kann).
SuiteOSD liefert, falls vorhanden, die schon bekannte kanonische Aufnahme an denselben
Owner. Beim Stoppen wird die echte Frameposition kopiert; ein noch laufender Baseline-Read
wird außerhalb des Control-Callbacks abgewartet, ohne neuen Read oder Blind-Retry.
Bei einem Profilwechsel wird verworfen; Core-CAS und Evidence-Vertrag bleiben bestehen.
Keine zusätzliche Datenbank, kein neuer Player, kein VAAPIVideo-Patch.
Regression für die Write-Entscheidung ergänzt; Build und reale VDR-Abnahme offen.

Der Statuscallback kann auch vom SVDRP-Thread ausgeführt werden. Er kopiert
nur native Ereignisdaten und den gemessenen Terminalframe in eine synchronisierte
Queue; Session-Map, Baseline, Timerprüfung und Schreib-Worker gehören dem
MainThreadHook. Die Profilrevision wird bereits beim Startsignal festgehalten.
Doppelte Stop-Meldungen verbrauchen dieselbe Session nur einmal.

### History presentation (0.9.44-dev)

Core main `6ea58a8a60735864de0333297893e6947079eb40`, `ContinueWatchingApiRuntime.cpp`: both device history endpoints return flat recording IDs, title and subtitle, not series or episode metadata. SuiteOSD renders the explicit canonical detail series name and zero-padded season/episode caption in both rails; no change to identity, position, account scope, SSE or native replay. Unit and visual fixture coverage added; CI and real-TV acceptance pending.

### Home width and three sidebar states (0.9.45-dev)

Seven full-size cards hidden/icon state, six expanded; staged Left/Right/Back, native actions and circular channel selection preserved. Layout, preview geometry, visible poster scheduling and native screenshot fixture updated. The seventh movie fixture has a unique rendered color. Unit, CI screenshots and real TV acceptance pending.

### Regression isolation and temporary Core status (0.9.46-dev)

0.9.38 (`aad3bf8`): detail only without known artwork ID; 0.9.39 (`4f415f6`) introduced serial title fallback before image/cache, unchanged in 0.9.40–0.9.42. CI #416 (0.9.43-dev) actual three-resolution `NATIVE_ARTWORK_FIRST PASS`, SSE recovery, 78 captures. Uncontended fixture poster dispatch medians (415→416) HD 4.230→8.720 ms, FHD 8.705→12.842 ms, UHD 30.037→39.401 ms, no measured speedup in that fixture; runner load not controlled. Add explicit held detail response until composed poster pixels are observed, measure actual visible elapsed time, sample all three sidebar states from composited pixels, and assert history episode facts in the actual footer. HTTP 502/503/504 distinguished from transport failure, retain existing scope and SSE contracts. Focus-only sidebar changes avoid full-frame redraw. New CI and hardware results pending.

### Home redundant reads and redraws (10.12.2026)

- Coalesce SSE hints for queued/active Home rail reads; no duplicate dependent genre/folder read when the selected identity is unchanged. Do not schedule poster work against an invalidated projection, even for an evicted card. Fresh authorized exact artwork references reuse existing unexpired private pixels in-place, independently refreshing canonical metadata; expired/no-store images still revalidate, since the Core artwork ID is reference-based, not a byte hash. Scope changes invalidate the working set. Render changed visible rails together rather than redrawing both on each readback. Native fixture checks cache reuse and canonical title recovery. CI and real TV performance pending.

- Follow-up: keep the same single-flight behavior for open collection refreshes; a later exact-ID hit in a neighboring rail cancels an obsolete stale candidate. Native EPG/timer snapshot changes still update local data without repainting a purely public recording viewport. The native fixture holds the movie rail GET across two additional SSE hints and asserts exactly one replacement and no additional read when navigating within the unchanged rail. CI pending.

## Shared genre artwork correction (11.12.2026)

Home uses the individual Core film and music SVGs in the existing installed
`channel-logos/vdr-suite-brand` directory, with canonical film IDs and
presentation-only music tag aliases. The existing poster worker, focus,
geometry and navigation are retained. The generic SVG is the unknown-genre
fallback; missing assets degrade to the existing matte. Native decoding,
build, package and physical TV acceptance are not yet verified. This change
does not establish a fix for missing native album covers.

## Installed PNG failure and shared worker correction (11.12.2026)

The operator log for 0.9.53-dev confirms nonempty native artwork reaches the
OSD decoder but is rejected; the bridge also returns existing 512px PNGs.
Use linked libpng for both file and memory PNGs, preserving the original
owner/cache. The exact host cause of the old loader failure is not established.
Schedule only one local genre job at a time in the existing worker set so
recording work can progress; missing SVGs are not successful matte images.
No new art, requests, caches or geometry. Physical TV and latency comparison
remain separate from automated PNG and SVG checks.

- 0.9.55-dev: local genre batch, motif identity, native runtime delivery test; physical TV acceptance remains open. Album PNG delivery confirmed by operator on 0.9.54-dev.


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


### WEATHER.5 – local native weather

Optional forecast service from weatherforecast 0.3.2 (config projection only if supported). Native Home worker copies bounded current/hourly/daily data; only while Home is open, at most once per minute, no provider HTTP or UI-thread service call. Existing Home cache retains the last valid snapshot on transient failure. The optional weather row follows all existing media rows; sidebar entry is above Home, not a renumbering of existing items. OK/Info open native details, Left/Right page hourly data, Back restores Home. Separate VDR setup preferences for sidebar and rail; key remains in provider and Suite Web settings. No Core login or remote VDR requirement. Full build, visual/TV acceptance and measured latency NOT_VERIFIED at source implementation.

### WEATHER.5 visual refinement (14.12.2026)

Real TV photo from installed 0.9.69~dev confirms five-day native weather rail and actual forecast data; maintainer rejected the block glyphs and approved the new rounded-card mockup with gradient cloud/rain and bright sunny icon. Implement original embedded SVG vectors (sun, moon, partly cloudy day/night, clouds, rain, snow, sleet, storm, fog, wind and drop) via the already-linked native SVG decoder. Prepare bounded opaque ARGB variants once per OSD geometry in the existing weather snapshot worker; no file/HTTP/decode on draw or focus. Reuse existing rounded frame cache; preserve actual provider icon mapping, five cards, navigation and real values. Separate emphasized maximum/minimum and blue rain probability. Native artwork and mapping regression coverage added. Physical TV visual/latency acceptance for 0.9.70~dev remains NOT_VERIFIED; mockup is design reference, not a screenshot of this build.

### WEATHER.5 / WEATHER.7 — acceptance evidence (15.12.2026)

- Product candidate [5b7df95](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/5b7df958a81cd19efae6ccacf4a13061be83217c), package 0.9.70~dev. [CI #478](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/49395729679): all 14 jobs SUCCESS, including artwork, navigation, VDR 2.8.3 and 2.8.4 compilation and Resolute package load (API 14 in both actual job logs). Screenshot diagnostic reports 32 captures each at 720p, 1080p and 2160p; not a dedicated weather visual test.
- REAL-YAVDR INSTALL: operator log 14.12.2026 22:32 shows installed 0.9.70~dev, VDR and Suite daemon active, suiteosd and weatherforecast started, current skin suiteosd. The transient lcars selection before plugin startup is followed by actual suiteosd selection. Maintainer's visual feedback after installation: “Sehr viel besser”. REAL-TV weather rail appearance accepted as an improvement; not proof of every detail-page, sidebar, remote or settings action.
- Native Home A/B diagnostic is non-gating and not fully PASS: 720p fast scenario fails waiting for initial_home_resolved during check_epg_schedule in tests/native-home-timing.py. Same assertion is present before the icon redesign in [CI #476](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/49276783971), also #477. Do not attribute it to the new icons or claim the general performance acceptance is complete.
- Comparable fast D-pad diagnostic p95 (old #476 / new #478, not physical TV): 720p 6.679/7.365 ms (24 samples each), 1080p 18.020/17.888 ms (18 each), 2160p 73.770/74.249 ms (18 each). These are general Home samples, not weather-active benchmarks; limited variation is not evidence of equivalent weather performance. Weather-specific cold/warm, actual provider read counts, simultaneous rails and real-TV latency remain NOT_VERIFIED. No new runtime or CI gate.
- No rebuild/reinstall for this documentation-only record. Main is not merged by this update; product candidate remains the installed and tested SHA.


## MP.6 – Native Videothek: Entwicklungsstand (24.12.2026)

Die verbleibende warme Videothek- und allgemeine Home-/Aufnahmen-Performance wird in der [Teilroadmap NP.0–NP.6](roadmap-native-performance-parity.md) zusammengeführt. Funktionaler Merge-Checkpoint und Performance-Abnahme werden getrennt dokumentiert.

- MP.6.10a–e: Cover, parallele Metadatenabfragen, Filmtitel, Schauspielerportraits, gemeinsamer Aufnahmedetail-Renderer, Personensuche und Menüposition unter Aufnahmen auf yaVDR visuell bestätigt.
- Navigationstest korrigiert: `272d1e0a6d5759c832b851909637556b07bf4eb3`; sechs lokale Regressionstestgruppen bestanden (Navigation nach Korrektur separat erneut geprüft).
- MP.6.10f.1: doppelte Verzeichnisabfrage bei Wiedergaberückkehr korrigiert (b7c2db4).
- MP.6.10f.2 (Quellcode-Kandidat): Videothek-Poster, Fanart und Cast-Porträts nutzen den vorhandenen 32-MiB-PrivateArtworkCache in NativeHomeCache mit Credential-/Profil-, Backend-, exakter Kandidatenreferenz- und Rasteridentität. Nur ausdrücklich private, zeitlich begrenzte HTTP-Antworten werden übernommen; die autorisierte Resolver-Antwort bleibt Voraussetzung. Der Resolver liefert no-store; Metadaten werden deshalb beim erneuten Öffnen autoritativ aufgelöst, nicht als alter Berechtigungsnachweis persistiert. Keine Gleichsetzung von Kandidaten- und Aufnahme-Artwork-IDs. Profil-/Recording-SSE-Revision verwirft veraltete Videothek-Readbacks. Keine neue Datenbank oder TMDb-Anbindung. HTTP-Fixture für Cache-Control und 403 ergänzt. Der Core-Kandidat ergänzt die vorhandene private 300-s-Bildpolicy für autorisierte Kandidatenbilder. Lokaler C++-Videothek-/Cache-Modelltest PASS (Profil, Backend, Variante, LRU, Ablauf, Clear und unveränderte Videonavigation). Vollständiger Build, HTTP-Fixture-Ausführung, weitergehende Metadaten-/Ansichts-Wiederverwendung, zusätzliche Invalidierungsregressionen und Kalt-/Warmmessung NOT_VERIFIED. Keine vollständige Release-Abnahme.

- MP.6.10f.2 Nachweis auf yaVDR: Maintainer-Protokoll für exakten SuiteOSD-Commit 89d810e: `HTTP_TEST_EXIT=0`, `VIDEO_CACHE_TEST_EXIT=0`; keine Installation und kein VDR-Neustart. Core-Kandidat 4498dc7 noch nicht als installierter Laufzeitstand bestätigt.
- MP.6.10f.3 (Quellcode-Kandidat): PrivateArtworkCache erhält generationstreue Writes/Reads, sofortige Profilinvalidierung, einmalige Revocation-Invalidierung und Worker-only Single Flight für exakt autorisierte Kandidatenbilder. Kein Cache-Hit aus abgelaufenen oder alten Antworten; no-store bleibt nur beim anfordernden Worker. Bestehende Aufnahme-Poster- und Priming-Worker benutzen dieselbe Generation. Videothek verwirft überholte Readbacks bei Profil-, Cache-, Verzeichnis- und Recording-Revision, beendet ausgemusterte HTTP-Worker über den vorhandenen Cancel-Vertrag und schützt die sichtbaren Karten. Zusätzlich zum gemeinsamen 32-MiB-Rastercache werden die lokalen Poster (24 MiB) und Cast-Porträts (8 MiB) begrenzt; ein einzelner vorbereiteter Backdrop bleibt auf 3840×2160 begrenzt. Bestehende Speicher-Messwerte zählen jetzt auch die Videothek-Raster. Keine neue Datenbank, API oder Rechteprüfung; Resolver-JSON bleibt no-store. UNIT/MODELL: Videothek-/Cache-Regression einschließlich paralleler Treffer, no-store, altem Worker nach Clear, wartendem Worker bei Invalidierung, wiederholtem Denial, Ausnahme und View-Rasterbudget lokal PASS. Vollständiger nativer Build, Produktionsintegration und reale Kalt-/Warmmessung NOT_VERIFIED. MP.6.10f.4 bleibt offen; kein Merge/Deployment.

- MP.6.10f.3 Nachweis auf yaVDR (Maintainer-Protokoll 24.12.2026): Produkt-SHA `f9a947d10b1d7cf222397c5be0348fe72f14cec9`, `VIDEO_PRIVATE_ARTWORK_CACHE`, `VIDEO_CACHE_SINGLE_FLIGHT`, `VIDEO_CACHE_INVALIDATION`, `VIDEO_VIEW_RASTER_BUDGET` und `VIDEO_BROWSER_TEST` PASS, `VIDEO_CACHE_TEST_EXIT=0`. Nativer inkrementeller Build gegen VDR 2.8.4 / API 14: `BUILD_EXIT=0`, `libvdr-suiteosd.so` SHA-256 `8d1badf9a148149cab99a4fdf0eaf4a449c4c574f96479d1796156dbf02cc6de`. Kein Deployment/Neustart; dieses Artefakt ist für MP.6.10f.4 wiederverwendbar. Core-Kandidatenlaufzeit und TV-Kalt-/Warmmessung weiterhin NOT_VERIFIED.

- MP.6.10f.4 Vorbereitung (24.12.2026): yaVDR-Paket `vdr-plugin-suiteosd_0.9.70~dev+mpapi7_amd64.deb` mit unverändertem f9a947d-Binary und passender VDR-ABI `2.8.4-0yavdr` erstellt; extrahierter Plugin-Hash identisch, `SUITEOSD_PACKAGE=PASS`. Auf ausdrückliche Maintainer-Freigabe wurde Core-main `2215c5c2c29f67e71f1074a9a1ce056ba42d5f7d` (Media Import Recovery V7–V8.3, MLD V9.1) konfliktfrei in `work/public-metadata-artwork` integriert: Merge `fc9630923830e3c7c9de8d462fb3bda990c817d4`; vollständiger Tree-Abgleich der disjunkten Änderungen, main unverändert. Alter Core-Kandidat 4498dc74 nicht mehr Deploy-Ziel. Neuer Core-Build, Runtime-Installation und TV-Messung NOT_VERIFIED. Laufender Legacy-Core ohne eingebettete Git-Identität erfordert den bestehenden geprüften Installer-/Backup-Vertrag; kein Deployment erfolgt.

- MP.6.10f.4 yaVDR-Nachweis (24.12.2026): Core-Integration `fc9630923830e3c7c9de8d462fb3bda990c817d4` mit `CORE_REGRESSION=PASS`, exakt versiegelter Build `BUILD=PASS`, `CORE_CANDIDATE=PASS`. Core-Apply scheiterte vor Binary-Austausch am bestehenden `DATABASE_BACKUP_TIMEOUT`, automatischer `DAEMON_ROLLBACK=PASS`; alter unversionierter Core blieb aktiv. Separates SuiteOSD-Update mit Aufnahmeschutz und geprüftem `mpapi6`-Rollback-Paket: `mpapi7` installiert, Plugin-Hash identisch zum f9a947d-Build, laufendes VDR-Mapping geprüft, `SUITEOSD_INSTALL=PASS`, VDR/Core/Agent aktiv; kein weiterer Core-Neustart und kein DB-Backup in diesem erfolgreichen Plugin-Update. Reale TV-Abnahme und vollständige Kalt-/Warmmessung mit aktiviertem Core-Cache-Control bleiben NOT_VERIFIED.

- MP.6.10f.4 TV-Abnahme 24.12.2026 (Owner-Rückmeldung und Foto): Nach Core-Neustart mit dem freigegebenen Binary-only-Installationsweg zeigt `mpapi7` wieder Cover, Film-Fanart und Cast mit Portraits (District 9, 6 sichtbare Mitwirkende von 12). Detailansicht laut Owner sehr schnell. Videothek-Cover auch beim zweiten Öffnen subjektiv noch zu langsam; Warm-Grid-Abnahme bleibt offen. Quellpfad: jeder sichtbare neue OSD-Eintrag ruft trotz vorhandener Raster erneut den no-store-Resolver auf, der bisher wiederholt TMDb-Suchen ausführt. Core-Kandidat `3517d95b5816a59f14b50feae64843c0b81621ae` hält intern bereits gematchte Filmtitel kurzzeitig vor (128 Einträge, 16 KiB Text pro Eintrag, 300 s feste TTL, Backend/Language/Credential-Digest/Titel/Jahr, LRU und Mutex nur für Speicheroperationen). Keine Authorization-/HTTP-Cache-Policy-Änderung, keine zweite Datenbank, kein zusätzlicher OSD-Cache; no-store bleibt erhalten. Isolierter C++-Cachetest PASS (TTL, Scope, LRU, Größe); vollständiger Core-Regressions-/Build-/TV-Nachweis noch offen.

- MP.6.10f.4 Erweiterte Owner-Anforderung: native Videothek, Aufnahmen und Home-Rails müssen mit der Web-Oberfläche bei gleicher sichtbarer Inhaltsmenge und auf derselben Hardware vergleichbar schnell sein. Quellcode-Audit: Web `HomeCacheScope.h` / `platform/home-cache-runtime.js` benutzen ausdrücklich browsergebundene opaque Grant-Scope-Nachweise und SSE-Fences; native `NativeHomeCache::startPublicPrime` verwirft no-store-Rail-Projektionen nach Worker-Abschluss, `cSuiteHome::launchHomeRead` lädt sie beim Neuöffnen erneut. Native Aufnahmen `metaFor` bearbeitet Karten einzeln über `readCanonicalRecording` (globale Suche -> exakter Detail-Nachweis -> Artwork), während das Web vorhandene Cover-IDs aus der kompakten Projektion und wiederverwendete Bildknoten nutzt. Ziel: denselben Core-Projektions-/Scope-/Invalidierungsvertrag für gekoppelte Geräte adaptieren, vorhandene Profile, Grants und native Wiedergabe-Identitätsprüfung erhalten, private Raster und kompakte autorisierte Ansichtsprojektionen im bestehenden Cache nutzen; keine zweite Datenbank, keine Browser-Session-Imitation. Erster unmittelbar belegter Fix: `NeedsFastResponse` hält den vorhandenen schnellen Dispatch in der Videothek auch für laufende Cover-, Cast- und Backdrop-Worker aktiv; zuvor endete er nach der reinen Verzeichnisabfrage, obwohl Readbacks ausschließlich in `processVideoKey` konsumiert werden. Kein Periodic-Polling im Core, kein neuer Worker. Native Build und reale Messung ausstehend; Änderungen mit der gemeinsamen Cache-Integration bündeln.

## MP.7–MP.13 – Weitere native MediaPlayer-Roadmap

Freigegebene Entwicklungsplanung vom 24.12.2026. MP.7 folgt auf MP.6.10f. Bestehende Core-APIs, native Owner, SSE, Metadaten, Suche und Cache-Infrastruktur wiederverwenden. Keine parallele Datenbank, kein zweiter TMDB-Client, keine neue Freigabestufe innerhalb der beauftragten Entwicklung.

| Arbeitspaket | Umfang und Abnahme |
| --- | --- |
| MP.7 | Wiedergabefortschritt und Weiterschauen: vorhandene Historie und Identitäten nutzen; Resume, Stop, EOF, unbekannte Dauer und Geräte-/Kontowechsel prüfen. Keine erfundenen Endzustände. |
| MP.8 | Videothek-Rails auf Home: vorhandene Rail-, Artwork- und Worker-Architektur nutzen; sichtbare Karten zuerst, keine blockierenden HTTP-Aufrufe beim Zeichnen. |
| MP.9 | Genres, Sammlungen, Filter und Sortierung: vorhandene Metadaten und Navigation wiederverwenden; große Bestände, Auswahl und Rückkehr prüfen. |
| MP.10 | Serienbibliothek: Staffeln und Episoden, eindeutige Identitäten und bestehende Serienmetadaten; keine Film-/Episoden-Verwechslung. |
| MP.11 | Gemeinsame Suche über Videothek, Aufnahmen und EPG: bestehende Suche und Personensuche erweitern; korrekte Zielaktionen und Rückkehr. |
| MP.12 | IPTV-VOD und Wiedergabelisten: MP.5 konkretisieren; bestehendes IPTV-Addon und MediaPlayer-Vertrag nutzen; Protokolle, Redirects, Zugangsdaten, Abbruch, Seek und unbekannte Dauer prüfen. |
| MP.13 | Integration, Paketierung und Release für yaVDR und MLD: Regression, ABI, Paketinstallation und echte TV-Abnahme getrennt dokumentieren; Merge nur nach ausdrücklicher Freigabe. |

MP.7a begonnen (25.12.2026). Die Rückkehr aus einer eigenen MediaPlayer-Sitzung prüft Profil und Fortschrittskontext vor dem Öffnen sowie die Dateikennung aus NP.4a nach dem Verzeichnis-Readback. Ersetzte Dateien am gleichen Pfad übernehmen die Auswahl nicht. MP7_PLAYBACK_RETURN_IDENTITY lokal bestanden. Fortschritt, Resume und die Unterscheidung von Stop und EOF bleiben offen. Der inaktive Status allein gilt nicht als Filmende. MP.8–MP.13 sind geplant. MP.14 bleibt optional und kein Release-Blocker.

## MP.14 – Optional upstream MediaPlayer API extension

Optional follow-up after the initial native
MediaPlayer integration. Not a release blocker.

- [ ] MP.14.1 Request correlation identifier
- [ ] MP.14.2 Playback termination reason
- [ ] MP.14.3 Session-bound control commands
- [ ] MP.14.4 Backward-compatible optional service API
- [ ] MP.14.5 Upstream coordination, PR and tests
- [ ] MP.14.6 SuiteOSD integration with v1.0 fallback

Preserve the existing upstream v1.0 ABI.
Prefer upstream integration over fork divergence.

### MP.7b – Letzte gemeldete Position bei Rückkehr

MP.7a Identitätstest auf yaVDR bestanden. SuiteOSD zeigt im unteren Hinweisbereich für den ausgewählten Film die letzte gültige aktive Position der eigenen Sitzung an. Unbekannte Dauer bleibt ausgeblendet. Inaktivität bedeutet keinen bestätigten EOF. Kein eigener persistenter Verlauf oder automatischer Seek. MP7_POSITION_EVENT prüft Sitzung, URI, Rücksprung und unbekannte Dauer. Tatsächliche Ereignisfrequenz, native Fortsetzung und EOF am TV offen.

### MP.7c – Fortschritt auf Filmkarten

Gemeinsamer playbackMeter für Aufnahmen und Videothek in Raster und Liste. Zeit wie web/frontend/home-continue-watching.js, bei unbekannter Dauer nur Zeit. Keine periodischen Statusabfragen. MP.7b.1 zurückgenommen.
Offen bleibt die verlässliche Quelle für die Stopposition. Der native EventKey enthält keine Position, Idle setzt sie zurück. Der bestehende continueWatching-SSE-Hinweis aktualisiert die autorisierte Aufnahmehistorie. Lokale Dateien haben keine kanonische recordingId. Keine Zuordnung per Titel, kein synthetischer Fortschritt. TV-Test offen.

### MP.7d/e – Bookmark-Ereignis für lokale Filme

vaapivideo ef967c2 auf yaVDR gebaut, API-Marker und MP7_BOOKMARK_EVENT bestanden, keine Installation. SuiteOSD edfd2aa ebenfalls gebaut. MP.7e übernimmt die einmalige native Bookmark-Entscheidung für die zugeordnete Rückkehr, auch nach Idle. Null entfernt die vorläufige Anzeige ohne EOF zu behaupten. Datei, Profil und Fortschrittskontext werden beim Anzeigen geprüft. Kein Status-Polling. MP7_BOOKMARK_RETURN lokal bestanden. Beide Plugins zusammen am TV noch zu prüfen. Keine dauerhafte kontoabhängige Synchronisierung lokaler Dateien über Core/SSE.

### MP.7f – Upstream-Mediaplayer 1.13.0

SuiteOSD nutzt Mediaplayer-Control-v1.0 / Mediaplayer-Event-v1.0 (9388 Bytes) und fällt auf die 1.12.x-API zurück. Session aus der Play-Antwort, Endgrund und Endposition aus dem Abschlussereignis, Titel über label, Stop mit onlySession, Rot startet von Anfang an. Die Fork-Patches für Titel (7388721) und Bookmark (ef967c2) werden mit 1.13.0 nicht mehr benötigt; keine Upstream-Patches offen. MP7_UPSTREAM_API lokal bestanden. Build unter VDR 2.8.4 und TV-Abnahme offen. Offen bleiben: kontoabhängige Synchronisierung lokaler Videos über Core/SSE, Weiterschauen für die Videothek, Kennzeichnung vollständig gesehener Dateien.


MP.7f – Live-Vorschau (26.12.2026): FirstPicture-v1.0 bevorzugt, FrameState-v1.0
nur bei fehlendem Service als Legacy-Fallback. Upstream 61cdbec dokumentiert
und implementiert dieselbe Stream-Generation mit First-Picture-Bit; der alte
Fork ef967c2 unterstützt beide IDs. Der bestehende HeroFrameGate bleibt
unverändert. Navigationstest deckt Priorität, gültiges Null-Readback,
Legacy-Fallback und fehlenden Provider ab. Native Test-Fixture nutzt die
Upstream-ID. REAL-VDR/TV und Paketabnahme des gemeinsamen Kandidaten offen.

UNIT: navigation_test.cpp einschließlich First-Picture-Service-Fallback lokal PASS.

## QA MP.7 – automatisierte Abnahme (26.12.2026)

`tools/yavdr_acceptance.py` prueft ueber svdrpsend (CHAN, HITK, PLUG vaapivideo
PLAY/STAT, PLUG suiteosd MPSTATUS), /proc und journalctl. MPSTATUS liefert nun
zusaetzlich Upstream-Kennung, exakten Quellenvergleich auf Wunsch, Endgrund,
Endposition, Entry-Fehler und nativen Replay-Zustand; alte ABI und Nutzung ohne
Argument bleiben erhalten. Keine neue Service-ABI. Start erfordert neue eigene
aktive Sitzung und passenden Medientyp, EOF den Endgrund Finished derselben
Sitzung. Fremdstart/-wechsel, laufende/nahe Timer und unvollstaendige Antworten
werden nicht als PASS gewertet. Schutzpruefung vor Tasten, Kanalwechsel und
Wiederherstellung; kein Stop fremder Sitzungen. Ohne Bookmark-Freigabe wird ein
nicht beendetes Video beim Cleanup nicht zwangsweise gestoppt. SVDRP kann
konkurrierende Bedienung oder neu angelegte Timer nicht atomar ausschliessen;
RUN=1 nur bei exklusiver Bedienung. Nicht lesbares Journal ist SKIP.

`tools/yavdr-qa.sh` baut exakte Git-Archive als normale Benutzer in eigenen
Verzeichnissen, erzeugt VAAPI-Changelog aus PLUGIN_VERSION falls noetig, blockiert
fehlgeschlagenen Still-Master-Test und prueft Paketname, Version, Architektur
und installierte Bibliothek fuer Rollback-Kandidaten. Bei Installationsfehler
automatischer Rollback mit Readback; laufende/nahe Aufnahmen haben Vorrang.
Installation und Wiedergabe nur explizit ueber INSTALL=1 bzw. RUN=1;
BOOKMARKS=1 kann den aeltesten der fuenf vorhandenen Bookmarks verdraengen.
Keine Aenderung oder Ruecksetzung vorhandener Checkouts.

UNIT lokal: 15 Python-Tests, Shell-Paket-/Rollback-Regression und
MP7_UPSTREAM_API=PASS. CI und Debian-Pakettest integrieren den QA-Selbsttest.
Review von c07eef5 und vaapivideo 6271a59: Claude fand keinen Produktfehler;
unabhaengige Teiltests bestanden. Vollbuild, Paketinstallation und echte
VDR-/TV-Abnahme NOT_VERIFIED. Optische/akustische Qualitaet, HDR-Ausgabe,
image-nex, mp3-DVD-LPCM24 und SuiteOSD-Navigation bleiben MANUAL_REQUIRED.

### MP.7 QA – yaVDR-Journal und Korrektur (26.12.2026)

Realer Paketbau, Installation, MPSTATUS/Event-Empfang, zwei Kanalwechsel und
Videostart PASS (072fff5cc055 / 837084b30b22). Pause-Abnahme abgebrochen:
HITK Pause wurde quittiert, danach neuer Timer 4 mit Flags 11 (Sofortaufnahme,
Recording), MediaPlayer-Endgrund Interrupted (4), Position 4640 ms und natives
Replay=1. Das passt zum VDR-2.8.4-Dispatch in vdr.c (kPause/kPlayPause ohne
Control bzw. mit Menü kann PauseLiveVideo auslösen); der exakte Menü-/Control-
Zustand zur fraglichen Millisekunde ist nicht belegt. Upstream cVaapiControl
verarbeitet kPause/kDown korrekt, wenn die Taste diesen Control erreicht.

QA verwendet jetzt ausschließlich sitzungsgebundenes MCTL (Pause, Resume,
relativer Seek und Stop) für den MediaPlayer, ohne HITK-Fallback. 900 bestätigt
nur die Warteschlange; MPSTATUS prüft tatsächliche Zustands-/Positionsänderungen
und den Stop-Endgrund Command (3). Interrupted (4) ohne Entry-Fehler bedeutet
unvollständige Abnahme, SKIP mit Nichtnull-Exit 3 (vorherige FAIL bleiben FAIL);
ein Entry-Fehler bleibt FAIL. Aufnahmeschutz/Unterbrechung beendet weitere
Bedienaktionen und erhält die Testmedien. Keine Timeränderung, kein Stop eines
fremden Replays und keine Kanalrestauration bei Unterbrechung. Normale
VDR-Timeshift-Bedienung wird nicht verändert. MCTL muss vor --run vorhanden sein.

20 Python-Regressionen einschließlich Sessionwechsel zwischen Status und
Command, interrupted mit REPLAY=1, Entry-Fehler, fehlendem MCTL und Verbot
globaler HITK; QA_SHELL und ROLLBACK lokal PASS. Erneute Paketinstallation und
Laufzeitprüfung mit MCTL auf yaVDR offen; keine Aussage zur TV-/Tonqualität.

### MP.7 QA – reale yaVDR-Abnahme und Abschluss (26.12.2026)

**INSTALLATION=PASS, QA_EXIT=0, PASS=33 FAIL=0 SKIP=3 MANUAL_REQUIRED=9**
auf Ubuntu 26.04.1 / VDR 2.8.4 / Plugin-ABI 14. Installierte Kombination:
SuiteOSD 0.9.70~dev+qa.072fff5cc055 (Produktstand 072fff5cc055),
VAAPI 1.13.0+qa.3df5235f8712 (Produktstand 3df5235f8712);
QA-Skript 303c1dbf8a34011a1c3a2e62421cef98014dd179.
Paket- und installierte VAAPI-Bibliothek vor/nach VDR-Start identisch:
SHA256 33ef86c179cf811ddf6ea6998ff47f966c8564a572c04d8fbf880240a6fba480;
geladene Bibliothek per Prozessmapping bestätigt. Audio-/Render-Gruppen
auch im laufenden VDR nachgewiesen. Alle drei Dienste aktiv.

Automatisiert PASS: Zapping, Video, Event-Empfang, MCTL Pause (Position
steht), Resume, Seek +10s, natürliches Ende (Finished=1), Bild und
sitzungsgebundener Stop (Command=3), FLAC24/PCM24, HDR10-/HLG-Dekodierung,
VDR während QA ohne Neustart, keine Journal-Fehlerzeilen. Keine erneute
Sofortaufnahme im Test. Nicht als Nachweis der physischen Fernbedienung
oder optischen/akustischen Ausgabe zu verstehen.

SKIP: Bookmark-Freigabe nicht gesetzt, FD-Liste des VDR nicht lesbar,
FirstPicture-Legacy-Fallback live nicht schaltbar (Unit bereits PASS).
MANUAL_REQUIRED (9): Live-Bild, Video/Ton, hörbare FLAC/PCM24-Ausgabe,
HDR10/HLG am TV, SDR-Fallback, image-nex HDR, mp3-DVD-LPCM24, OSD-Navigation
und Rückkehr, OK-Fortsetzen/Rot-Neustart. Diese bleiben ausdrücklich offen.

QA-Nacharbeit ohne Produkt-Rebuild: Versions-, Status-, Architektur-,
ABI-/Pfad- und bytegenauer Bibliotheksvergleich getrennt mit Diagnose,
vor und nach dem VDR-Start; ABI auch beim Sourcen des Helfers ermittelt.
Die zuvor fehlgeschlagene Sammelprüfung ist im Einzelfall nicht vollständig
rekonstruiert (bei einem Folgeblock war ABI nicht gesetzt); der explizite
Vergleich funktionierte auf yaVDR. Neue QA-Versionen ordnen innerhalb
derselben Basis nach Zeitstempel in Nanosekunden statt SHA, mit installiertem
gleichbasigem QA-Stand als Untergrenze (+qa.v<Zeit>.<SHA12>; auch größer
als alte hexadezimale QA-Suffixe). Bereits gebaute Pakete bleiben unverändert.

Ressourcenprüfung zählt RSS und Threads auch bei fehlenden FD-Leserechten;
FD-Wachstum wird nur bei zwei echten FD-Zählungen bewertet, sonst SKIP.
Optional --sudo-fd-count bzw. SUDO_FD_COUNT=1 erlaubt nur nichtinteraktives,
lesendes sudo ls für /proc/<VDR-PID>/fd, kein Root-QA-Prozess und keine
Rechteänderung. --check-resources liefert eine rein lesende Momentaufnahme.
UNIT: 25 Python-Tests und Shell-Paket-/Versions-/Rollback-Regression PASS.
Die neue Ressourcenmessung über Wiederholungszyklen auf realem VDR bleibt
offen; keine nachträgliche Umwertung der drei historischen SKIP.

### MP7 – Native Bookmark-Anzeige nach Artwork-Refresh

TV-Befund: District 9 zeigt unmittelbar nach Öffnen den Fortschritt; nach
30–60 Sekunden erneuter Metadaten-/Coverdarstellung verschwindet er.
Codeursache: Die bisher einzige lokale Return-Position wurde an
`progressScopeRevision` des Core-SSE gebunden; auch ein regulärer Disconnect
invalidiert diese Revision. Die Videothek hatte zudem keine Readback-Liste
für vorhandene native Bookmarks. Core-Projektions-/Artwork-Caches sind
weiterhin actor-scoped; sie besitzen nicht den lokalen Wiedergabestatus.

Der optionale native Readback `Mediaplayer-Bookmarks-v1.0` liefert höchstens
fünf vorhandene gespeicherte Positionen. Lesen beim Öffnen/Rückkehr und nach
terminalem Player-Event, nicht pro Artwork-Callback oder Karte. Ein
bestätigter leerer Snapshot löscht die Anzeige; Legacy-Return bleibt bei
fehlendem Service datei- und profilgebunden, unabhängig vom SSE-Reconnect.
Grid, Liste und Detail-Tasten verwenden denselben Status, Rot startet
auch in der Detailkarte von Anfang an. Bestehende setup.conf unverändert;
bei alten Bookmarks ohne bekannte Dauer wird die Zeitposition statt eines
erfundenen Prozentbalkens angezeigt. Dauer nach neuem Stop ist im nativen
Snapshot während der VDR-Laufzeit verfügbar.
Regression: mehrere Bookmarks, erneute Metadaten/Kartenzeichnung,
SSE-Scopewechsel, EOF/Entfernung, alte Dauer unbekannt, Legacy-Fallback.
TV-Abnahme offen: mindestens 60–90 s warten, OK/Rot, Grid/Liste/Detail,
Stop und erneutes Öffnen; keine fremden Bookmarks für QA verändern.

### MP7 – Folgekorrektur Cover-Refresh

Siehe NP.4c / MP7 in roadmap-native-performance-parity.md: Recording-SSE
nicht als globale Filmkandidaten-Invalidierung behandeln, fehlende Poster
separat wiederholen, bestätigte Daten beim Refresh sichtbar belassen und
identische Readbacks nicht neu zeichnen. Native Bookmark-Funktion
unverändert. Kein VAAPI-/Core-Update für diese Folgekorrektur nötig.

### MP7 – Exakte Fortschrittsbalken für alte Bookmarks

yaVDR-TV-Abnahme 26.12.2026 für SuiteOSD 8814a2d / VAAPI c728821:
vier vorhandene Bookmarks und dynamische Fortsetzen-Tasten sichtbar;
Maintainer bestätigt unveränderte Anzeige auch nach zehn Minuten.
Fortschrittsbalken alter Bookmarks fehlten weiterhin, weil setup.conf
nur die Position speichert. Optionalen nativen Worker-Readback für
fehlende Dauer einmal je geöffneter Ansicht/Bookmark-Revision nutzen;
nur exakte URI+Positionsübereinstimmung ergänzt die Dauer. Kein neues
Artwork- oder Metadaten-HTTP, kein automatisches PLAY, keine Änderung
der gespeicherten Bookmarks. Fehlende/ungewisse Dauer bleibt als
Fortsetzen-Zeit sichtbar. Lokaler Snapshot-/Stale-Readback-Test PASS;
vollständiger Build, realer FFmpeg-Probe-Test und TV-Balken offen.


### MP7 – Videothek im Home-Kartenstil

TV-Abnahme 26.12.2026: Fortschrittsbalken mit exakten Gesamtdauern auf
SuiteOSD b9bc4eb / VAAPI 500a789 sichtbar. Nach Maintainer-Fotoreferenz
gleiche abgerundete Rahmen, opaker Cover-Verlauf und cyanfarbener Fokus wie
Home; Titel, Zeit und Fortschritt in dieser Reihenfolge innerhalb der Karte.
Sechs Spalten bleiben unverändert. OK ist dynamisch; rote Aktion mit
Farbfeld nur beim Fortsetzen, blaues Farbfeld für Liste/Kacheln.
Lokale Zusammensetzung nutzt das vorhandene begrenzte Cinema-LRU, keine
zusätzlichen Artwork-/Metadaten-Abfragen; bei Profilwechsel und Verlassen
werden Videothek-Komposite entfernt. Native Bookmarks und Player unverändert.
Navigation/Layout-Selbsttest PASS; optische TV-Abnahme der neuen Darstellung am 26.12.2026 PASS (siehe Abschluss unten).


### MP7 – Maintainer-Abnahme und Main-Freigabe (26.12.2026)

**MP7 lokale Videothek: PASS / Main-Merge ausdrücklich freigegeben.**
Getestete Produktstände: SuiteOSD 1841c3096a3a6b084b2d88eba3fb66e5213d9047
und VAAPI 500a789aff9b2d9ac309c2f4692e6902879bd47f (Upstream 1.13.0).
Das TV-Foto bestätigt die abgerundeten Home-Karten, Cover-Verlauf, Fokus,
Titel, Zeit und Fortschrittsbalken sowie die dynamischen farbigen Aktionen.
Die vier alten Bookmark-Positionen bleiben sichtbar; der Maintainer
bestätigt die Cover-/Bookmark-Stabilität (10 Minuten) und den abschließenden
manuellen Test OK-Fortsetzen, Rot-Von-Anfang-an und Fortschritt nach Stop
mit „Pass“. Die vorausgegangene automatisierte Abnahme bleibt unverändert
PASS=33 FAIL=0 SKIP=3 MANUAL_REQUIRED=9 (historischer Testlauf, QA_EXIT=0).
Nicht einzeln belegte manuelle HDR-/SDR-/Audio-/image-nex-/mp3-/Live-TV-
Prüfungen und FD-Zählung bleiben gesonderte Hardware-Nachweise; kein
pauschales PASS für alle neun ursprünglichen manuellen Prüfpunkte.
Kein zusätzlicher Produktbuild für diesen Dokumentations-/Merge-Schritt.
„No Artwork“-Lokalisierung und genauer Rotton sind optionale UI-Nacharbeit.
Kontogebundene lokale Verlaufssynchronisierung/Weiterschauen und vollständig
angesehen bleiben Folgeaufgaben; MP8ff. werden getrennt fortgeführt.

CI des getesteten SuiteOSD-Produktstands: [Native VDR 2.8 build and artwork tests, Run 51947155420](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/51947155420), SUCCESS (VDR 2.8.3/2.8.4 und Headless-Tests).

### MP.8 – Lokale Videothek auf Home (26.12.2026)

Implementierung auf dem freigegebenen MP7-Main-Stand: native lokale Film-Bookmarks
als Präfix der bestehenden Weiterschauen-Rail (keine neue Historie, keine
Kontosynchronisation); bestehende Core-Aufnahmen und Weitere-Karte bleiben.
Neu in der Videothek: maximal 14 Filme nach Datei-Änderungsdatum, begrenzte
rekursive Worker-Suche (4096 Einträge, 32 Ebenen), keine Symlink-Verfolgung.
Bei Teilauswahl wird diese angezeigt. Lokale Filme bleiben gerätegebunden.
OK setzt fort/startet, Rot startet von Anfang an, Info öffnet vorhandene
Videothek-Details zur exakten Datei. Direkte Home-Wiedergabe kehrt zur
entsprechenden Rail zurück; nach EOF kann der Bookmark entfallen.
Bestehende native Bookmark-/Dauer-API, privater Artwork-Cache und begrenzte
Videothek-Metadatenworker; kein neuer Core-/VAAPI-Vertrag. Keine Bookmark-
Dateiänderung aus Home. Keine periodische Inventar-Neusuche; neue Projektion
beim Öffnen/Quellenwechsel/Bookmark-Revision und nach Verlassen der Videothek.
Headless: check-mediaplayer inkl. MP8_HOME_LOCAL_PROJECTION PASS; Navigationstest
PASS. Vollständiger nativer VDR-CI-Build erfolgreich (Run 51954243966).

**MP.8: Maintainer-TV-Abnahme PASS; Main-Merge ausdrücklich freigegeben (26.12.2026).**
Getesteter Produktcommit: `dff550fba68e4ba1e5249a5e313d03156726ec80`.
Der Maintainer meldet nach der vorgelegten manuellen Home-Abnahmecheckliste
„pass“ und erteilt anschließend ausdrücklich die Merge-Freigabe. Die einzelnen
Prüfungen werden damit als gemeinsame Maintainer-Abnahme dokumentiert, nicht
als separat protokollierte Messwerte. [CI-Build SUCCESS](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/51954243966).
Kein zusätzlicher Produktbuild für diesen Dokumentationsschritt. VAAPIVideo
und Suite-Core bleiben unverändert.

### MP.9a – lokale Videothek: Filter und Sortierung (26.12.2026)

- Arbeitsstand nach MP.8: Gelb öffnet die Filter-/Sortierauswahl im aktuellen Ordner. Kombinierbar sind Bookmark-Status, Dateisprache, Dateijahr, Genre und Sammlung; Sortierung nach Dateititel A–Z/Z–A, Änderungsdatum oder Dateijahr. Unterordner bleiben erreichbar. Auswahl über die bestehende Dateiidentität, auch bei Wiedergaberückkehr.
- Genres und Sammlungen ausschließlich aus expliziten lokalen gleichnamigen Film-NFOs (begrenztes, bedarfsgesteuertes Lesen im Worker; gemeinsame Genre-Klassifikation). Keine zusätzlichen Provideraufrufe, keine Änderung von Bookmarks, kein erneuter Coverabruf durch Filter selbst. Ohne NFO keine automatische Genre-/Sammlungszuordnung.
- `make check-mediaplayer`: PASS, einschließlich `MP9_LOCAL_FILTER_SORT_COLLECTION` (kombinierte Filter, Auswahl nach Sortierung, 10.000 Einträge, unzulässige NFOs), MP.7/MP.8-Regressionen. Vollständiger Pluginbuild und TV-Abnahme stehen aus.
- MP.9 bleibt offen für automatische Genre-/Sammlungsmetadaten und ordnerübergreifende Ansichten: Der vorhandene Core-Film-Resolver liefert diese Felder noch nicht. Bestehenden Resolver und vorhandene Metadaten-/Cachearchitektur erweitern statt eines zweiten Providers. Keine Main-Freigabe vor Abnahme.

### MP.9b – Provider-Facetten und Ordnerübergreifende Ansicht (26.12.2026)

- MP.9a durch Maintainer am TV als PASS gemeldet. Bereich im gelben Menü umschaltbar: aktueller Ordner oder inklusive Unterordner; Auswahl, Rückkehr und Playback über exakte lokale Dateiidentität. Keine Symlink-/Hidden-Übernahme.
- Grün im Filterdialog ergänzt fehlende Genres/Sammlungen automatisch anhand bestätigter Filmidentitäten über Core `metadata/resolve` mit `includeFacets:1` (Core b2ffb0e98f6013063b076dc1b057e67628c86957). Explizite NFO-Angaben haben Vorrang. Ein einzelner laufender Lookup, keine Cover-Requests im Abgleich; Wiederverwendung der kompakten Facetten im bestehenden NativeHome-Owner auch nach Schließen, Wiedergabe und erneutem Öffnen (30 Minuten, Quelle/Profil/Artwork-Epoch und Dateiidentität; kein erneuter Providerabruf für gültige Fakten), lokale Fakten bei Ausfall erhalten, kein zweiter TMDb-Client. Der Abgleich beginnt nicht automatisch bei jedem Öffnen/Redraw. Abbruch/Scopewechsel beendet laufenden Bedarf; bei Wiederaufnahme überspringen bestätigte Fakten unveränderte Dateien. Unit-Regressionsnachweis für Scopewechsel und Ablauf der Facetten im vorhandenen NativeHome-Owner: PASS. Keine persistente globale Datenbank.
- `make check-mediaplayer`: PASS, `MP9_SUBTREE_PROVIDER_FACETS` sowie MP.9a/MP.7/MP.8. Core Provider-Test PASS. Native VDR 2.8 build and artwork tests [CI #51962168608](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/51962168608): PASS für Produktcode `1ccf6f37f3ea38285dd7edcc344695cba7fea95e`.
- yaVDR am 27.12.2026: Core-Kandidat `3e47a8b00eda3a5487861ea587c3ec7090035f08` gebaut, SQLite-Sicherung und Installation PASS; SuiteOSD `0.9.70~dev+qa.v1798352670958459819.1ccf6f37f3ea` gebaut und installiert, Paketidentität PASS, Smoke-Test PASS=4 FAIL=0 SKIP=2 MANUAL_REQUIRED=9, alle drei Dienste aktiv. VAAPIVideo unverändert; Core beim OSD-Update nicht neu gestartet. Keine Main-Merges.
- Maintainer-Entscheidung 27.12.2026: MP.9b-REAL-VDR/TV-Abnahme und reale Performance-Messung in die MP.13-Gesamtabnahme verschoben (derzeit keine Unterordner und zu wenig geeignete Bibliotheks-Testdaten). Nicht als PASS oder vollständige Abnahme ausweisen. Dort Bereich mit Unterordnern, Grün bis Ergebnis, Genre/Sammlung wählen, Wiedergabe/Stop, Rückkehr, Cover-/Bookmark-Stabilität und alten Core/NFO-Fallback prüfen. MP.10 kann unabhängig fortgesetzt werden; kein Main-Merge und kein weiterer Build für unveränderten MP.9b-Code.

### MP.10a – Lokale Serienbibliothek (27.12.2026)

- Gelbes Filtermenü: Ansicht Filme/Serien im bestehenden Ordner- oder Unterordnerbereich. Serien, Staffeln und Episoden sind navigierbar; Staffeln und Episoden werden numerisch sortiert. Zurück stellt die vorherige Auswahl wieder her. Virtuelle Gruppen sind nicht abspielbar, Episoden behalten den exakten Dateipfad, die Inventaridentität und ihre Bookmarks.
- Eindeutige SxxEyy-Dateinamen und Episoden-NFOs mit showtitle/season/episode; mehrdeutige Episoden werden nicht falsch gruppiert. Gleichnamige Serien aus getrennten Serienordnern bleiben getrennt. Erkannte Episoden werden nicht an den öffentlichen Filmresolver gesendet.
- Lokale Serien-/Staffel-/Episodenposter (poster, seasonNN-poster, episode-thumb/poster) über bestehenden Artwork-Worker und Cache; keine zusätzlichen Netzwerkabfragen im Renderpfad. Begrenztes Lesen ohne Symlink-Folgen. Fehlende Poster verwenden vorhandenen Platzhalter.
- Gezielter lokaler C++17-Test `MP10_LOCAL_SERIES_HIERARCHY=PASS`; bestehende MP.7–MP.9-Tests und `MP7_UPSTREAM_API=PASS`. Nativer Plugin-Build/CI und echte TV-Abnahme noch nicht bestätigt; MP.13 enthält die verschobene Gesamtabnahme.
- MP.10b offen: sichere Online-Serienmetadaten und Serien-/Staffel-/Episoden-Artwork über den vorhandenen Core-Vertrag erweitern; Filmresolver nicht zweckentfremden. Keine Änderungen an Core oder VAAPIVideo für MP.10a, kein Main-Merge.

### MP.10b – Online-Serienmetadaten und Artwork (27.12.2026)

- MP.10a native Plugin-CI [#52071763238](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/52071763238) PASS für `34a0d9fd8402c56afa96aa932fab4ad733b5bf65`.
- Vorhandener Core-Resolver `metadata/resolve` mit kind=series, exakter Staffel-/Episodennummer, optionalem Episodentitel und explizitem Serienstartjahr. Nur bestätigte TMDb-Serien-/Episoden-ID und passende Parent-/Koordinaten übernehmen. Keine neue lokale Matchinglogik, kein Film-Lookup für erkannte Episoden, keine Dateipfad-/Bookmark-Mutation. Serien-/Episodentitel und Episodenbeschreibung im vorhandenen UI; Staffelbeschriftung numerisch.
- Optionaler lesender Staffel-Kandidat im Core [8e4f4c2e59a5](https://github.com/hotzenplotz5/vdr-suite/commit/8e4f4c2e59a5be563170109a3eb325844941096c) ohne neue Grants, ohne Schemaänderung; keine Nutzung der assignment-geschützten Staffelsuche. Älterer Core, fehlender Staffel-Kandidat (bestehendes Providerlimit 20), nicht unterstützte Specials (Staffel 0), mehrdeutiger Treffer und Offlinefall behalten lokale Daten; bei bestätigter Serie ohne passendes Staffel-/Episodenbild Serienposter als Fallback. Lokale Poster haben Vorrang. Kein neuer Provider/Cache.
- Sichtbare Karten über bestehende Worker und private Artwork-Rastercache; exakte repräsentative Episode als Metadata-Evidence für Gruppen (Auswahl bleibt stabil). Gleiche bestätigte Referenzen und frische, identische Episodenauflösung im selben Credential-Kontext wiederverwenden. Vorhandene lokale Raster zuerst anzeigen, keine synchrone I/O im Renderpfad. Wiedergabe/Bookmarks bleiben lokal und unverändert. Vorbild: bestehender Web-Media-Import-Resolver sowie Home-Serienhierarchie; Kodi/Plex-Vergleich realer Ladezeiten nicht verifiziert.
- `MP10_SERIES_LOOKUP_IDENTITY=PASS` und weitere neun lokale C++17-Regressionen PASS; HTTP-Regressionen und Core-Runtime-Test ergänzt, lokale vollständige Ausführung wegen fehlender json-c-Entwicklungsheader bzw. vollständigem Core-Checkout nicht möglich. CI und reale yaVDR-Identität, Anzeige, kalte/warme Performance, Netzwerk-/Grant-Fallback und TV-Abnahme getrennt in MP.13. Keine Installation oder Main-Merges.

### MP.11 – Gemeinsame Suche mit lokaler Videothek (27.12.2026)

- Bestehende Suche um eine vierte Treffergruppe „Videothek“ ergänzen. Ein Suchbegriff, unveränderte Core-Aufnahmen-/EPG-/Personensuche; personenbezogene Suche bleibt auf Aufnahmen und EPG beschränkt. Keine weitere Login-Hürde, kein neuer Core-/VAAPI-Vertrag.
- Lokale Suche im bestehenden Videowurzelbereich inklusive Unterordnern: Dateititel/Dateiname, expliziter Film-NFO-Titel/Originaltitel, Serien-/Episodentitel, SxxEyy und Jahr; alle Wörter müssen vorkommen (ASCII und deutsche Umlaute ohne Groß-/Kleinschreibung). Keine Online-Vollbibliothekssuche, keine lokale Personenindexierung. Gleiche Titel aus getrennten Ordnern bleiben unterscheidbar. Reale Dateien statt synthetischer Gruppen, numerische Episodenreihenfolge. Hidden-/Symlink-Ausschluss und vorhandene Tiefengrenze.
- Ein abbrechbarer Worker-Lauf je expliziter Suchanfrage beim Wechsel zur Videothek, keine periodische Neusuche beim Rendern/Blättern. Sichtbare Treffer verwenden vorhandenen Artwork-Worker und privaten Cache. Offline bleiben lokale Treffer und vorhandene Bookmarks nutzbar. OK nutzt vorhandene native Wiedergabe (Start/Fortsetzen); Rückkehr stellt Suchbegriff und exakte Datei-Auswahl wieder her. Nach Austausch einer Datei kein Start über veraltete Identität.
- Gezielter C++17-Test `MP11_LOCAL_GLOBAL_SEARCH=PASS` einschließlich NFO-only Episode, Originaltitel, Wortkombination, Umlaute, exakte Identität, numerische Reihenfolge, Hidden/Symlink, fehlender Quelle, Abbruch, Tab-/Seitennavigation; alle MP.7–MP.10-Regressionsmarker PASS. Vollständiger nativer Plugin-Build/CI und reale OSD-/Performance-/Offline-Abnahme noch offen. Web-Parität: bestehende Core-Suchgruppen bleiben erhalten; native lokale Dateien sind gerätegebunden. Kodi/Plex-Vergleich realer Ladezeiten nicht verifiziert.
- MP.13: gemeinsame TV-Abnahme einschließlich Suche über Unterordner, Serien/NFO, identische Titel, Blättern, kein Cover-Reload beim Wechsel, Start/Fortsetzen und Rückkehr zur Trefferliste, Core-Offlinefall und Ressourcenmessung. Keine Installation oder Main-Merges für MP.11.

### MP.12a – Native Wiedergabelisten und Netzwerk-Player-Grundlage (27.12.2026)

- MP.11 nativer VDR-CI [#52075019669](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/52075019669) SUCCESS für `5fcde80d7591db0f4693af421ecb1c9fa9cd4ca5`.
- Lokale, explizit vom Benutzer gewählte M3U/M3U8-Dateien im konfigurierten Videothek-Ordner und seinen Unterordnern werden als Wiedergabelisten in Kacheln, Liste und gemeinsamer Suche angezeigt. Vorhandene native Dateiprüfung, Wiedergabe-Service und exakte Auswahlrückkehr; OK spielt über vorhandenen nativen Player, Rot beginnt im Browser von Anfang an. Keine Film-/Serienmetadaten, kein erfundener Listenfortschritt, keine Aufnahme in Film-Home-Rails oder Filmfacetten. Der native Player ist alleiniger Parser, Playlist-/Entry-Owner und HLS-Demuxer; Listen selbst werden beim Browsen nicht geöffnet. Nur eigene vertrauenswürdige Listen verwenden (native Player-Auflösung von Listeneinträgen, auch außerhalb des Ordners und Netzwerk-URLs, bleibt unverändert).
- VAAPIVideo [82ae01c8e4f7](https://github.com/hotzenplotz5/vdr-plugin-vaapivideo/commit/82ae01c8e4f7e0f17243211f79950e8509e0b6e9) nutzt die effektive HTTP(S)-Playlist-URL nach Redirect, löst relative/root-relative und scheme-relative Referenzen richtig auf, lässt absolute signierte URLs unverändert und hält HLS im FFmpeg-Demuxer. Eigene URI-Logs, URI-abgeleitete Titel und Bookmark-Menü geben keine Netzwerk-URI aus. FFmpeg-/Fremdlogs und bestehende native URL-Bookmark-Persistenz sind davon unberührt; keine Core-Provider-Credentials an den Client übergeben. Vorhandene Sessionsteuerung, Timeout/Interrupt und Bookmarks unverändert.
- C++17 `MP12_NATIVE_PLAYLIST=PASS` einschließlich M3U/M3U8, Dateiersatz, Hidden/Symlink, Suche, Film-/Serien-/Home-Trennung; MP.7–MP.11 Regressionen PASS. VAAPI C++20 `MP12_PLAYLIST_URL=PASS`, Bookmark-/SVDRP-Test PASS, zusätzlich realer libavformat AVIO-Readback der effektiven Redirect-URL per lokalem HTTP-Fixture PASS. Vollständige Plugin-Builds und reale TV-/Netzwerk-Abnahme nicht verifiziert. MP.13: lokale Wiedergabelisten, direkte autorisierte HTTP(S)-VOD/HLS, Redirect, Stop bei Netzwerkausfall, Seek/nicht seekbar, unbekannte Dauer, Entry-Wechsel, Rückkehr und Ressourcen messen.

### MP.12b – IPTV-Add-on-VOD (offene Integration, kein paralleler Owner)

- Geprüfter Core-main `341c6d7b71c369c63cda8d2a358159f11d63fcdf`: Add-on-README und vorhandene `M3uSourceRuntime`, `IptvCatalogRepository`, `IptvNativeRelay`; bestehender API-v1-Live-Session-Pfad `/api/v1/addons/iptv/playback-sessions` hält Provider-URLs privat und liefert einen autorisierten fMP4-Livestream mit Cookie. Der Vertrag ist Live-spezifisch; explizite VOD-/Radio-Einträge sind laut Add-on-Vertrag nicht abspielbar. Native TS-Relay ist kein VOD-Such-/Seek-Vertrag. Nicht heimlich Live-Admission erweitern, Provider-URLs an SuiteOSD liefern oder zweiten Player/Provider bauen.
- Noch erforderlich im bestehenden IPTV.8/12-Owner: autorisierte private VOD-Quellenauflösung mit opaker stabiler Identität, endlicher/seekbarer Session bzw. ehrlicher unbekannter Dauer, autorisiertem native-player-kompatiblen Transport ohne Provider-Credentials, Exit/Release und Resume; danach die vorhandenen SuiteOSD-Player-/Rückkehrwege anbinden und in MP.13 abnehmen. MP.12a abgeschlossen auf Quell-/Unit-Ebene, MP.12b nicht abgeschlossen. Keine Änderungen am Core-main oder parallelen IPTV-Branches, keine Installation oder Main-Merges.

### MP.13 – Gemeinsame MediaPlayer-Abnahme (27.12.2026)

- Produktstände für die gemeinsame yaVDR-Abnahme fest pinnen: SuiteOSD `f621716b6da0c714018e40167304b2f1796c54ec` (MP.12a, nativer VDR-CI [#52076397620](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/52076397620) SUCCESS), VAAPIVideo `82ae01c8e4f7e0f17243211f79950e8509e0b6e9` (MP.12a, lokale URL-/FFmpeg-Regressionen PASS), Core `8e4f4c2e59a5be563170109a3eb325844941096c` (work/public-metadata-artwork). Das zuletzt bestätigte installierte Core-Binary war `3e47a8b00eda3a5487861ea587c3ec7090035f08`. Core separat mit vorhandenem Daemon-only-Installer und dessen DB-Risikoprüfung behandeln; keine erneute pauschale Datenbanksicherung oder automatischer Apply.
- QA-only-Änderung: `tools/yavdr-qa.sh` mit optionalem privatem `QA_CACHE`, `BUILD_ONLY=1`, `MP13=1` (gezielte VAAPI-Migration/Bookmark-Dauer/Still-Master-Checks und reguläre SuiteOSD-Pakettests). Erfolgreiche Kandidaten über vollständigen Produkt-SHA, VDR-ABI, VDR-Entwicklungsversion, Architektur, QA-Rezept und Paketmetadaten/SHA256 wiederverwenden. Atomare Quittung erst nach erfolgreichem Build; korrupte oder unpassende Artefakte nicht wiederverwenden. `QA_PREVIOUS` erlaubt vorhandene exakte Rollback-Pakete vor Download/Repack zu nutzen; identische installierte Pakete benötigen keine erneute Installation. QA-Helfer separat aus QA-Commit beziehen, Produkt-Checkout unverändert lassen. Normale Benutzer-Builds, keine Installation während der Build-Phase. Neu erzeugte QA-Versionen behalten die bisherige monotone Versionierung; Wiederverwendung ändert die existierende Paketversion nicht.
- Lokale Shell-Regression `MP13_PACKAGE_REUSE=PASS`, `QA_SHELL=PASS`, `ROLLBACK=PASS`: Wiederholung ohne zweiten Build, beschädigter Kandidat verworfen, ABI-/Rezeptwechsel, exakte Paketidentität und Rollback. 25 Python-QA-Selbsttests PASS auf vorhandenem Teststand. Vollständige aktuelle native Paketbuilds auf yaVDR und Core-Kandidat noch offen.
- Abnahme nach separater Installationsfreigabe und Aufnahme-/Wiedergabeschutz: MP.7 Basis (Live-Zapping, Video/Audio, FLAC/PCM24, HDR10/HLG/SDR, Bildwechsel, DVD-LPCM, Navigation, OK/Rot, Bookmarks/Fortschritt und stabile Cover nach Wartezeit); MP.9 Filter/rekursive Unterordner; MP.10 Serien/Staffeln/Episoden, NFO und Artwork; MP.11 gemeinsame Suche, identische Titel, Rückkehr zur exakten Auswahl und Offlinefall; MP.12a lokale M3U/M3U8, autorisierte HTTP(S)-VOD/HLS, Redirect, Entry-Wechsel, Stop bei Ausfall, Seek/nicht seekbar und unbekannte Dauer. Kalte/warme Ladezeiten, RSS, Threads, FD sofern lesbar, Journal und unveränderte VDR-PID während der Wiedergabetests erfassen. Vorhandene Bookmarks nicht für Testzwecke ändern, außer ausdrücklich erlaubt. Fehlende reale Unterordner/Medien als MANUAL_REQUIRED offen führen, nicht als PASS.
- MP.12b IPTV-VOD verbleibt in der IPTV-Roadmap als eigenständige Vertragsintegration; keine zweite Player-Implementierung. MLD-/Hardware-Abnahme separat offen. Kein Main-Merge und keine Installation in dieser Vorbereitung; MP.13 erst nach tatsächlicher Abnahme schließen.

### VAAPI 1.14 – Bild-in-Bild in SuiteOSD (01.01.2027)

- VAAPIVideo 1.14.0 mit Suite-Migration auf yaVDR/VDR 2.8.4 installiert (Paket `1.14.0+qa.v1798754581919510605.191a03eb3b1e`). Nutzerprotokoll: DVB-Gerät 2, NDR FS HH HD, H.264 1280×720 Hardware, erstes Bild nach 490 ms, Fenster 480×270, Status nach 20 Sekunden stabil, sauber geschlossen. Sichtprüfung am Fernseher offen.
- Taste 9 auf einer gewählten Live-/Jetzt-/Gleich-Senderkarte sowie in der EPG-Sender-/Programmauswahl öffnet das native PiP-Aktionsmenü. Die Sender-ID kommt aus dem jeweiligen nativen Snapshot; die bisherige Sendernavigation, Farbtasten und Live-Vorschau bleiben erhalten. Befehle `PIP` über den vorhandenen VAAPIVideo-SVDRP-Owner direkt im VDR-Hauptthread; keine externe SVDRP-Verbindung, kein zweiter Tuner-/Decoder-Owner, kein neuer Service. Nur bei erfolgreicher Antwort schließt das OSD zur Vollbildwiedergabe; bei Fehler oder fehlendem Owner bleibt die Auswahl erhalten. Position/Größe/Transparenz weiterhin im VAAPIVideo-Setup.
- Lokale C++17-Tests `make check-pip check-navigation check-epg-timeline` PASS; nativer Plugin-/Paketbuild und reale OSD-Abnahme offen (insbesondere Senderwahl, Abbruch, keine verfügbare Empfangsressource, Wechsel, Position, Tausch, Hauptbild und Ausschalten). Webfrontend-Steuerung separat offen; keine Änderungen an VAAPIVideo oder dessen Setup.


### PIP.3 – Bild-in-Bild während nativer Wiedergabe (01.01.2027)

- PIP.1 SuiteOSD `320c15f4d88a` und PIP.2 Web `f08f30890de5` /
  `9ee2019763af`: auf yaVDR installiert. Web-Status, PiP ein/aus,
  Senderwechsel und Bildtausch authentifiziert bestätigt; kompakte
  Web-Oberfläche vom Maintainer akzeptiert. TV-Bildabnahme separat.
- Bei aktivem nativem Replay (Aufnahme oder VAAPI-Datei) öffnet der normale
  VDR-Menüeintrag **VDR Suite** das native PiP-Menü. Der vorhandene
  VDR-Kanaleditor wählt die native Kanal-ID, OK oder „Gewählten Sender als
  PiP anzeigen“ übergibt sie direkt an den bestehenden VAAPIVideo-PIP-Owner.
  Ein/aus, vor/zurück, Ecke, aus, explizites Live-TV-Übernehmen und Blau für
  Status; Erfolg schließt nur das Menü, Fehler bleibt sichtbar. Zurück
  beendet das Menü, nicht das Replay. „Startseite öffnen“ erhält den
  bisherigen Zugang; aus Suite-Aufnahme-Info führt 9 ebenfalls ins Menü.
- Kein Abfangen der Replay-Tasten 7/9, kein Eingriff in VDR-Control,
  MediaPlayer-Service, Tuner, Decoder oder Bookmarks. `swap` während
  Replay ist bereits vom VAAPIVideo-Owner nicht unterstützt; `show`
  beendet laut dessen nativem Vertrag die Wiedergabe. VDR/VAAPIVideo
  behalten ihre eigene Resume-/Bookmark-Speicherung; keine künstliche
  zweite Session, kein automatisches Wiederanlaufen.
- Abnahme: gezielte C++17-Tests für Replay-Menüauswahl, Native-PiP-Befehle,
  Status und Priorität vorhandener Home-/Personensuche-/Video-Rückkehr
  PASS; eigenständiger Menükopf gegen VDR 2.8.4 syntaxgeprüft.
  Vollständiger nativer Build, tatsächliche Replay-/PiP-Bildkomposition,
  Menü-Return und Resume nach Live-TV-Übernahme bleiben real zu prüfen.
  Keine erneute PIP.1/PIP.2-Webabnahme und keine VAAPI- oder Core-Änderung.
