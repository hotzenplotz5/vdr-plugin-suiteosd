# EPG TV-Redesign – Freigabe 10.12.2026

Die vier ausdrücklich freigegebenen 16:9-TV-Mockups (Jetzt & Gleich, horizontal,
vertikal, Senderprogramm) sind die visuelle Referenz für diesen EPG-Branch.
Die neue blaue EPG-Palette, cyanfarbener Fokus, rote Jetzt-Linie und farbige
Fernbedienungspunkte ersetzen ältere widersprechende EPG-Farbvorgaben;
andere Suite-Ansichten bleiben unverändert. Die gezeigten Programmdaten sind
Illustrationen, keine Quelle für Produktionsdaten.

Native VDR-Owner, vorhandene Navigation, sechs Ansichtsmodi, Timer, TVScraper,
ZapCache, API-v1-/Pairing- und History-Verträge bleiben erhalten. Keine neue
EPG-Datenhaltung, keine HTTP-Migration.

Erster Kandidat: gemeinsame EPG-Kopf-/Fußzeile, EPG-Farben, Jetzt-&-Gleich-Spalten,
vertikale sechs Spalten, rote Jetzt-Markierung und Zeitaktualisierung ohne
Neuauswahl bei Leerlauf. 1600x900 bestehender logischer Canvas skaliert auf OSD.
Die zusätzlichen Entwürfe für Suche, Aufnahmen, Timer und Konflikte sind
noch keine implementierten Funktionen. Weitere Arbeit: exakte Mockup-Treue
(Gradienten, Radien, Fokus, Sidebar, Artwork), native Schedule-Aktualisierung,
Auswahlstabilität, Timer-Readback und echte TV-Abnahme. Kein main-Merge.

Nachweis: UNIT/CONTRACT, BUILD, CI, PACKAGE/INSTALL, REAL-VDR/TV separat.

## Native Aktualisierung und Timerstatus

EPG-Snapshots werden bei der vorhandenen NativeHome-VDR-Revision asynchron
nachgeführt. Senderidentität, Gruppe, Zeitfenster und ausgewähltes Event
bleiben bei Readback erhalten; offene Details/Timerbestätigung werden nicht
umadressiert. Timeranzeige stammt ausschließlich aus nativen VDR-Timern und
deren bestätigtem Readback. Keine zusätzlichen API- oder Polling-Verträge.

## Darstellung und Integrationsnachweis

Rote native Timerindikatoren in den EPG-Listen und Zeitachsen, rote Jetzt-Badges,
Vollbild-Sendungsdetails und kontextabhängige Farbtasten. Der native Timerweg
bleibt unverändert; die Auswahl wird über VDR-Kanal-ID, Event-ID und Startzeit
gegen den aktuellen VDR-Bestand aufgelöst. Die Bestätigung nutzt weiterhin
VDR-Voreinstellungen; ein vollständiger Timereditor ist noch nicht umgesetzt.
Der vorhandene isolierte VDR-Test wurde um echte EPG-Tasten, Timer-LSTT,
externes DELT, unveränderte Auswahl und die vier Farbtastenpixel erweitert.
Testergebnis und reale TV-Abnahme getrennt nachweisen.

## Sendergruppen

Taste 0 öffnet die native Gruppenübersicht. Links die tatsächlichen VDR-
Gruppentrenner und Trefferanzahlen, rechts die zugehörigen Sender/Logos.
Pfeile, OK und Zurück bedienen Auswahl und Vorschau; 0 blättert innerhalb
des Auswahlmenüs weiter. Die Filterung bleibt bei der vorhandenen EPG-
Gruppenlogik. Keine erfundenen Favoriten und keine Änderung der Kanalliste.

## Angrenzende TV-Oberflächen

Die freigegebene EPG-Palette wird opt-in auf die vorhandenen Suchseiten,
den Aufnahmebrowser sowie den nativen Timerlisten-/Timereditor-Skin
übertragen. Funktionslogik, tatsächliche Tastenbelegung, bestehende
Aufnahmevorschau, native Timer-/Konflikt-Owner und Public-v1-Suche bleiben.
Die separate Bildschirmtastatur und Ergebnisliste bleiben eigene Seiten;
der bestehende Vier-Spalten-Aufnahmebrowser behält seine Live-TV-Vorschau.
Die epgsearch-Konfliktliste selbst und der vollständige Timer-Entwurf
benötigen noch weitere Gestaltungs-/Integrationsarbeit.

## Vollständiger nativer Timereditor

Aus der EPG-Aufnahmebestätigung öffnet Grün den vorausgefüllten VDR-Editor
(cMenuEditTimer, nachgewiesen in VDR 2.8.3 und 2.8.4). OK bleibt der bisherige
Schnellweg mit VDR-Voreinstellungen. Der native Editor bearbeitet Start/Stop,
VPS, Priorität, Lebensdauer, Datei/Ordner, Wiederholung, Pattern und ggf. Peer.
Vor Erstellung wird die tatsächliche native Kanal-/Eventidentität neu geprüft;
vorhandene Timer werden im nativen Editor geöffnet. Keine eigene Timerlogik.
Ein einmaliger Main-loop-Handoff schließt das SuiteOSD vor Erzeugung des Editors
und stellt nach Speichern/Abbruch EPG-Ansicht und Auswahl wieder her. Aktualisierte
Daten werden aus VDR gelesen. Die bestätigte Sendung bleibt maßgeblich;
falls sie verschwunden ist, wird keine andere Sendung als Detail geöffnet.

Der native Integrationstest prüft zusätzlich Grün aus der EPG-Bestätigung,
VDR-Editor-Öffnung, Abbruch ohne Timer, Speichern mit LSTT-Readback und
Rückkehr zur ursprünglichen Sendung. Nur der isolierte Test-VDR wird mutiert.

## Native Konfliktmenüs

Upstream epgsearch `0118b4129c3601c04c7483f2fd04b604d4a2a980`,
`menu_conflictcheck.c`: Beide Konfliktmenüs melden `mcTimerEdit` und
verwenden feste native Tab-/Zeilenformate. Suite-Skin erkennt ausschließlich
diese Formate und zeichnet tatsächliche Sender-, Prioritäts-, Zeit-, Geräte-
und Aufnahmeanteilwerte in der Liste und im Detailbereich. Nicht erkannte
Zeilen bleiben generisch; keine erfundene Konfliktursache. Alle Aktionen und
die Berechnung bleiben bei epgsearch. Headless-Vertragstest und nativer
Handoff mit ausdrücklich simulierter Owner-Fixture ergänzt; reales epgsearch
und TV-Abnahme getrennt nachweisen.

## Getrennter EPG-Nachweis

Der bestehende nicht blockierende Replay-Mark-Pixeltest brach bereits auf
main `833bf703` ab (CI #373, VDR-2.8.4-Job 148994850372). Derselbe Abbruch
ist auf #380, Job 149003366556, vor den neuen EPG-Tests belegt. Ein grüner
Workflow ist deshalb kein Nachweis der nativen EPG-Aktionen. Der bestehende
Test bleibt unverändert aktiv; zusätzlich wird die EPG-/Timer-/Konflikt-
Teststrecke im selben diagnostischen Job unabhängig ausgeführt. Kein neuer
Gate, keine Änderung an Replay/History, kein Verschweigen des alten Fehlers.

## OSD.VISUAL.0 – Native Screenshot Infrastructure (10.12.2026)

Nur der bestehende Testprovider `suiteosdtestoutput` erhält einen opt-in
RGBA-Bildpuffer. Die bereits von VDR zusammengesetzten Dirty Rectangles
werden vor DestroyPixmap unter Beachtung von OSD-Offset und Bildgrenzen
übernommen. SNAP exportiert den tatsächlich aktiven Frame als PNG inklusive
Alpha-Kanal. Keine Bildgenerierung, keine Änderung an Produktcode/VAAPIVideo,
keine Aufnahme des Live-TV-Videoplans. Die Testmenüführung verwendet SVDRP
und echte native Remote-Keys, isolierte EPG-/Core-/Konflikt-Fixtures. Die
PNG-Dateinamen werden mit der beobachteten Menüidentität abgeglichen;
SHA256, Auflösung, Commit und Fixture-Zeit stehen in manifest.json.
Die CI exportiert HD, Full HD und UHD, auch bei partiell fehlgeschlagener
Diagnose. Bestehende Timing-/Replay-Tests laufen ohne Bildpuffer weiter.
Noch kein pixelgenauer Baseline-Vergleich: relative EPG-/Uhrzeiten und
Schriften/Artwork müssen für eine reproduzierbare Freigabereferenz fixiert
werden; Bildschirmbilder sind keine reale TV-Abnahme.

Der visuelle Test verwendet zusätzlich eigene abstrakte SVG-Testlogos,
keine echten Senderlogos. Jede Auflösung enthält eine HTML-Galerie
(`index.html`) mit Links auf die unverkleinerten PNGs. Das Manifest enthält
auch einen etwaigen Abbruchgrund; bereits erzeugte Bilder bleiben erhalten.

## OSD.VISUAL.1 – Lokaler Screenshot

Produktiver SVDRP-Befehl PLUG suiteosd SNAP, Standardpfad
/srv/pictures/screenshots, konfigurierbar im Plugin-Setup. Native
cDevice::GrabImage(false)-Schnittstelle (P6 RGB), PNG über libpng, eindeutige
Dateinamen. VAAPIVideo v1.10.1 src/device.cpp und src/osd.h belegen native
OSD-Komposition bei verfügbarem Videobild. Keine Änderung des Ausgabeplugins.
Testprovider liefert bewusst ein 2x2-PNM für den produktiven Exporttest,
kein Nachweis echter VAAPI-Pixel. CI #389 erzeugte vor dem späteren
Navigationsabbruch 33 echte OSD-PNGs (11 je Auflösung), Artefakt 16387882540.

## Integration mit History (10.12.2026)

Der von Maintainer als funktionsfähig bestätigte History-Stand aus main
`0a8407c18a68698bf3708634c768b3d66ebb72de` (PR #1) wird vollständig in den
EPG-Branch übernommen. History-API, Statuscallbacks, native Resume-Semantik,
SSE-Scope-Invalidierung, Lifecycle und zugehörige Regressionstests bleiben
unverändert. Zwei Kontextüberschneidungen in suiteosd.c werden kombiniert:
cstdint/strings.h und Initialisierung von seenProgressScopeRevision vor dem
EPG-Timereditor-Rückkehrpfad. Paketversion 0.9.38~dev unterscheidet den
kombinierten Kandidaten vom vorherigen EPG-only-Paket. Keine Änderung an main,
kein Eingriff in die produktive History. Build/CI und reale kombinierte
TV-Abnahme separat nachweisen.

## TV-Feedback nach Installation 0.9.38-dev

Die bisherige helle EPG-Palette wird durch Home (webBackground/webSurface/
webCard/webFocus) ersetzt; kein blaues Headerband, Farbtasten bleiben.
Native Pixel-Coverage statt dreier grober Rundungsstreifen, dieselben
auflösungsabhängigen Sidebar-Vektorglyphen wie Home. Logische 1600x900
Geometrie bleibt auf tatsächliche OSD-Pixel skaliert. Kein Output-Patch.
Kompakte Aufnahme-Rails unterscheiden kanonische von Roh-Titeln und nutzen
bei fehlendem Metadatentitel den bestehenden begrenzten Detailworker.
Serien-Episodengruppen und Identität bleiben; kein pauschales Entfernen von DE.
EPG-Testfixtures vollständig initialisiert statt Warnungsunterdrückung.
History-Lifecycle, Resume und Scope-Regeln unverändert. Reale PNGs und
OSD-Ausgabegröße noch durch Betreiber bereitzustellen; TV-Abnahme offen.

## Native Bildvergleich 0.9.39-dev → 0.9.40-dev

Die bereitgestellten 63 PNGs bestätigen die gemeinsame Home-Palette.
Sidebar-Glyphen entsprechen der tatsächlichen 13er-Navigation (Aufnahmen,
Einstellungen, Musik, Suche, VDR-Menü); Home und EPG teilen die Vektoren.
Horizontale Titel erhalten zwei gemessene Zeilen, die Jetzt-Markierung
wird an den exakten Zeitpositionen ausschließlich in Karten-Zwischenräumen
gezeichnet. Senderprogramm ohne echte Fanart nutzt die freie Fläche für
Titel und Beschreibung; Sendungsdetails ohne Bild nutzen die ganze Breite.
Aufnahmen behalten vorhandene Navigation/Videovorschau, aber 2:3-Poster
und separaten Titel-/Episodenbereich statt Datumszeile. Kein Eingriff in
History, Wiedergabe, Timer-Owner oder Core-API. PNG-/TV-Abnahme getrennt.

Der visuelle Test bewahrt den kalten Home-Frame gesondert auf und nutzt
anschließend den vorhandenen nativen Refresh (Taste 0). Ein Fixture-Marker
wird erst beim Flush eines tatsächlich gezeichneten synthetischen Programms
emittiert. Die Hauptreferenz ist somit nicht mehr nur der erste leere Frame;
vollständige Artwork-Readiness ist weiterhin eine separate Diagnose.
Auch der Home-Fokustitel respektiert den bereits aufgelösten kanonischen
Titel bei vorhandener Artwork-ID. Native Timer-Skin respektiert weiterhin
VDRs konfigurierten OSD-Rand; kein globaler Geometrieeingriff.

## Ergänzter nativer Nachweis (10.12.2026)

CI #407 (`754f748`) bestätigt den unveränderten Schnittmarken-Pixeltest und
die unabhängige EPG-/Timer-/Konfliktstrecke. Die Fixture respektiert den
VDR-Default-OSD-Owner und prüft tatsächlich gezeichnete EPG-Daten unabhängig
von transienten Home-Hinweisen. CI #409 (`a43e869`) ergänzt zwei PNGs je
Auflösung: Vorschau ARD und ZDF und gefilterte horizontale Zeitleiste.
72 PNGs mit geprüften Manifest-Hashes/Abmessungen, native Auswahl zweier
Sender und unveränderter laufender Kanal; kein TV-Gerätenachweis.
0.9.41-dev korrigiert kanonische Home-Titel nach erfolgreichem Detail-Readback,
ohne zusätzliche Requests oder History-Lifecycle-Änderung. Zusätzlicher
SSE-Recovery- und Kompakttiteltest für Papillon und Rom implementiert;
neue CI-/Paket-/TV-Abnahme getrennt nachweisen. Siehe Roadmap.
