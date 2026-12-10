# Freigegebenes TV-Home – Designvertrag

**Freigabe:** Nutzer am 23.11.2026, nach mehreren Entwürfen. Die finale visuelle Vorlage ist die ausdrücklich mit „Perfekt!!! Los!“ bestätigte TV-OSD-Ansicht, abgeleitet aus dem echten VDR-Suite-Webfrontend-Home.

## Maintainer-Freigabe 10.12.2026 – Home ohne permanente Sidebar

Verbindlich: Sidebar standardmäßig verborgen (7 Karten); Links am Anfang eines Rails oder Hoch im Live-Hero zeigt nur Symbole (7 Karten), weiteres Links zeigt Symbole und Beschriftungen (6 Karten). Rechts/Zurück schließen stufenweise; Hoch/Runter und OK bleiben auf den vorhandenen Menü-Ownern. Auswahl, Scrollposition, zirkuläre Hero-Sendernavigation und 2:3-Poster bleiben erhalten. Zwei gecachte Vollbildraster, schmale Icon-Fläche direkt gezeichnet, keine dritte Vollbildkopie. Reale TV-Abnahme und neue CI-Screenshots stehen noch aus. Diese Vorgabe ersetzt die früheren widersprechenden Sidebar-/Spaltenvorgaben.

## Maintainer-Freigabe 09.12.2026 – Home v2, separater Covertext

Zwei größere sichtbare Rails, sechs Karten mit eigenständigem 2:3-Poster und opakem Titelbereich darunter. Keine permanente rechte Detailspalte; kompakter Fokuskontext im unteren Band, vollständige Details über Info bzw. bestehende OK-Aktion. Die native Live-TV-/Timer-/Aufnahmenavigation und sämtliche Rails bleiben erhalten. EPG-Fallbackbilder bleiben bei nativer Invalidierung sichtbar bis zum gültigen Ersatz. Webreferenz: `home-recording-discovery.js`, `.media-home-discovery-artwork` und `.media-home-discovery-copy`. Reale TV-Abnahme und Performance-Messung offen. Diese Entscheidung ersetzt widersprechende historische Größen- und Detailspaltenvorgaben.

### TV-Feedback nach Home v2 (09.12.2026)

Überschriften vollständig sichtbar: die opaken Kartenrahmen dürfen den Textbereich nicht überzeichnen. Sechs Karten bleiben erhalten, Abstände und eingeklappte Iconleiste etwas schmaler. Die Leiste öffnet sich weiterhin bei Fokus und schließt bei Verlassen. Das bestehende Header-Zeichen bleibt vorerst. VDR bleibt Owner der Mute-Taste; Home zeigt den tatsächlichen Stummzustand an. Alternative Sender im Live-Hero sollen bei verfügbarer Ressource als echte Vorschau mit Audio/Mute und möglichst vorgewärmtem Empfang erscheinen. Kein eigener Decoder/Player; hierfür ist ein belegter nativer Ausgabe-/Tuner-Vertrag erforderlich. ScaleVideo allein skaliert nur den aktuellen Sender. Reale Abnahme offen.

## Maintainer-Freigabe 09.12.2026 – ruhiges Webfrontend-Design (historisch)

Direkter Fotovergleich am TV und im realen Webfrontend: Home-Layout,
Kachelgröße (136 × 204), sechs Kacheln, Live-Karussell und rechte Detailspalte
bleiben unverändert. Dunkle Flächen, dezente Rahmen und klarer Fokus ohne
Neon-/Glow-Effekte; EPG-Artwork mit Logo und getrenntem opakem Textbereich.
Keine Mini-Buttons und keine separate Aktionsfokusebene innerhalb der EPG-Kacheln.
OK auf laufender Sendung: nativer Senderwechsel; OK auf folgender Sendung:
Details. Rot/Record: vorhandener nativer Timerdialog, Info: Details.
Kontextabhängige Bedienhilfe im bereits freien unteren Rand. Native Timer-,
Wiedergabe- und Plugin-Owner, Caches und Berechtigungen bleiben erhalten.
Diese Freigabe ersetzt frühere widersprechende Licht-/Button-Entwürfe.
Referenz: Webfrontend `home-live-hero.js` (Blob
`6bb23d09a5a09669b3752e3111030805a2df85e9`) und `style.css` sowie
der Fotovergleich. Reale TV-Abnahme bleibt separat.

### Übergreifende Farbangleichung (09.12.2026)

Die dunkle gemeinsame Palette gilt ebenso für native Menüs, Timer, EPG,
Aufnahmen, Suche, Einstellungen, Kanal-/Replay-/Audio-Einblendungen und
beide Bildergalerie-Ansichten. Fokus bleibt klar erkennbar, mit gedeckter
Auswahlfläche statt leuchtend blauem Vollflächen-Hintergrund. Das freigegebene
Galerie-Raster und die Karussell-Perspektive, Spiegelung und Steuerung bleiben
erhalten; kein Neon-Halo. Die orange EPG-Jetzt-Markierung, funktionale
Farbtasten und Statusfarben bleiben erhalten.

## Layout

- Dunkles, ruhiges **VDR-Suite-Design**; keine neue Streaming-App-Ästhetik.
- Fixierte Kopfzeile mit VDR-Suite, aktuellem Kanal und später realen Statusdaten.
- **Links standardmäßig nur Icons.** Fokus/Navigieren auf die Leiste klappt die Beschreibungen **aller** Icons zugleich auf; Verlassen klappt sie wieder zu. Keine zweite, permanent offene Beschriftungsleiste.
- Startbereich: **Live-TV-Informationen** (Sender, Jetzt, Als nächstes, Zeit/Progress); rechts das aktuelle TV-Programm **wenn die Ausgabeplugin-Schnittstelle eine solche Einbettung erlaubt**.
- Darunter vertikale, fortsetzbare Home-Abschnitte in dieser Reihenfolge:
  1. **Was läuft jetzt** – horizontale Sender-/Sendungskacheln;
  2. **Was läuft als nächstes** – gleiche Kanalnavigation, folgende Sendung;
  3. **Aufnahmen** – Kacheln mit Aufnahmetiteln und optionalem lokalem TVScraper-Artwork;
  4. spätere Home-Abschnitte entsprechend tatsächlichem VDR-Suite-Webfrontend (z. B. Weiterschauen), sobald Daten/Player-Vertrag vorhanden.
- **Vertikales Scrollen ohne sichtbaren Scrollbalken**. Horizontal durch die Kacheln navigieren, mit Fokusrahmen und automatischem Versetzen des sichtbaren Bereichs.
- Kein doppeltes Menü, keine riesigen Kacheln/Glüheffekte; niedrige Informationsverluste gegenüber Webfrontend.
- Fernbedienungspfeile, OK, Zurück. Farbtasten nur für echte vorhandene Funktionen belegen.

## Technische Implementierungsetappen

1. **Jetzt:** nativer VDR-Menüeinstieg, Headless-Navigationsmodell, 32-Bit-OSD-Darstellung, reale lokale EPG-Daten und Aufnahmetitel. Die erste Umsetzung darf Text-/Farbflächen statt Artwork verwenden und kennzeichnet unverdrahtete Aktionen ausdrücklich.
2. **Danach:** Live-TV-Bildeinbettung/Ausgabeplugin und Bild-/Artwork-Rendering **nur nach echter API-/Hardwareprüfung**; Fokushandoff zu Teletext und HbbTV ohne Fork.
3. **Danach:** weitere direkte VDR-/Plugin-Menüs und -Aktionen, außerdem die bestehenden lokalen Suite-/Agent-Schnittstellen für Media Tools, Image und andere Suite-spezifische Addons. Public API v1 ist für VDR-eigene lokale Funktionen keine Voraussetzung.

Das Projekt ist ohne angeschlossenes Ausgabeplugin **baubar und navigationsseitig testbar**, aber **nicht visuell auf einem realen TV abnehmbar**. Die aktuelle Implementierung zeichnet vorläufig ein explizit als solches gekennzeichnetes Live-TV-Vorschaufeld: Sie darf keinen fremden Streamplayer erfinden oder das ganze Fernsehbild als skaliertes Video ausgeben.

## Quellenbasis

- Nutzerfreigabe am 23.11.2026 und echte Home-Ansicht als visuelle Referenz.
- VDR-2.8.3-Schnittstellen: `cOsdObject`, `cOsdProvider`, `cChannels`, `cSchedules`, `cRecordings`.
- VDR-Suite-Webfrontend und bestehende Source-Owner im Hauptrepo.

## VDR-eigene Daten- und Menüanbindung (23.11.2026)

Die nativen VDR-Schnittstellen bleiben die Quelle für Sender, aktuelle/folgende Sendung, Timer und Aufnahmen. Der Home-Hero verwendet für den eingeschalteten Sender `cSchedule::GetPresentEvent()` **und** `GetFollowingEvent()`; die beiden horizontalen Senderreihen verwenden dieselben VDR-Schedules. Damit werden keine zweiten EPG-Berechnungen angelegt.

Bei **OK auf der eingeklappten/ausgeklappten Seitenleiste** startet die ausgewählte native Funktion:

| Sidebar | Umsetzung |
| --- | --- |
| Home | Suite-Home, Fokus wieder im Hauptinhalt |
| Live-TV | Suite-OSD schließen, zum laufenden Bild |
| EPG | Native Suite-EPG-Zeitleiste auf Basis lokaler VDR-Schedules, im bestehenden Webfrontend-Design; VDR-Programmführer bleibt separat verfügbar |
| Aufnahmen | Native Suite-Kachelansicht mit VDR-Ordnern, TVScraper-Genre, Detailansicht, Direktwiedergabe und optionaler Live-Vorschau via `ScaleVideo()` |
| Timer | VDR-Direktmenübefehl `kTimers` |
| Einstellungen | Gemeinsames natives Suite-OSD-Dashboard; VDR-Setup/Plugin-Setup weiter über `kSetup`, Suite-OSD-Vorschau über denselben VDR-Plugin-Setup-Schlüssel |
| HbbTV | Vorhandenes `web`-Plugin, `cRemote::CallPlugin()` |
| Teletext | Vorhandenes `osdteletext`-Plugin, `cRemote::CallPlugin()` |
| Suchtimer | Lokales `epgsearchonly` oder direkter epgsearch-Service Epgsearch-searchmenu-v1.0; Hauptmenü als Fallback. Kontextuell Gelb: natives Konfliktmenü. |

Die Direktmenü-Befehle werden **in der VDR-Hauptschleife** verarbeitet; bloß `osSchedule` oder `osTimers` aus einer `cOsdObject`-Ansicht zurückzugeben, würde diese Menüs nicht öffnen. Der ursprüngliche Suite-Home-Screen bleibt bei dieser Übergabe unverändert; tiefere VDR-Menüs behalten vorerst ihre native Skin-Gestaltung. Die konsistente Rückkehr zu Suite-Home ist Teil der weiteren OSD-/Skin-Integration und ist **noch nicht** auf dem echten VDR getestet.

**Noch offen:** Kontextbezogenes Öffnen einer ausgewählten „Als Nächstes“-Kachel als VDR-Sendungsdetail mit Timeraktion, Senderlogos und die reale TV-/Artwork-Darstellung auf Hardware, Videovorschau als echtes Bild-in-Bild, eine einheitlich gestaltete native Suchtimer-Ansicht und weitere Suite-Addons. Eine allgemeine EPG-Menüöffnung ist ausdrücklich **nicht** gleichbedeutend mit dem ausgewählten Sendungsdetail.

Die VDR-Hauptmenüs, Wiedergabe, Timer und HbbTV bleiben bei ihren bestehenden Eigentümern. Kein Fork von `vaapivideo`, keine zusätzliche Browser-/Playerinstanz und keine neue Autorisierungslogik.

## Maintainer-Entscheidung 07.12.2026: Media Tools zurückgestellt

Media Tools sind aus der aktiven OSD-Roadmap und Sidebar herausgenommen. 13 Einträge bleiben; die vorhandene Geometrie und Icons der übrigen Funktionen bleiben erhalten. Keine OSD-Aktivierung oder Encoding-Einstellungen; Core/Web und gespeicherte Werte bleiben unverändert. Historische Media-Tools-Angaben unten gelten nicht mehr als aktueller Umfang.

## Entscheidung: lokaler VDR statt Public API v1 für Suchtimer

Das Suite-OSD läuft im selben VDR-Prozess wie die übrigen VDR-Plugins. Daher erfolgt die Suchtimer-Navigation **direkt lokal**, ohne HTTP oder Public API v1. Der Suchtimer-Eigentümer bleibt `epgsearch`; es wird kein eigener Suchalgorithmus und keine zweite Datenhaltung implementiert. `epgsearchonly` bietet, falls installiert, über `Epgsearch-searchmenu-v1.0` den direkten Sucheinstieg. Seit 07.12.2026 wird ohne dieses zusätzliche Plugin derselbe direkte Service über den VDR-Hauptschleifen-Handoff aufgerufen; das reguläre `epgsearch`-Hauptmenü bleibt Fallback, falls der Dienst nicht verfügbar ist. Gelb bei fokussiertem Timer-/Suchtimer-Eintrag öffnet den nativen Epgsearch-conflictmenu-v1.0-Dienst. Ein echter VDR-Test mit Service-Fixture ist ergänzt; die tatsächliche epgsearch-/TV-Abnahme bleibt offen.

Keine Änderung an der Public API v1 der übrigen Clients.

## Native TVScraper-Kacheln (Code-Stand 0.3.0)

- Aufnahmequelle: VDR-`cRecordings` (Titel, Datum, Dateipfad, vorhandene VDR-Beschreibung und Wiedergabe).
- Zusätzliche Daten: installiertes VDR-`tvscraper`-Plugin über `GetScraperVideo`, während der `cRecording`-Zeiger mit `LOCK_RECORDINGS_READ` gültig ist. Serien-/Filmtitel, Episode, Veröffentlichungsdatum, Beschreibung und priorisiertes Bild in Querformat/Banner/Poster werden kopiert. Datei-Bilddekodierung erfolgt **nach Freigabe** des VDR-Locks.
- Bilder: lokal gespeicherte JPEG- und PNG-Dateien, skaliert auf ein kleines natives OSD-Bild ohne HTTP, neue Datenbank oder eigenen Scraper. Fehlende/Beschädigte Dateien fallen auf die normale Kachel zurück.
- Fokus und Info: `Info` auf einer Aufnahmekachel zeigt Metadaten oder VDR-Beschreibung. `OK` bleibt VDR-eigene Wiedergabe.
- Bis zu 48 sichtbare/zuletzt besuchte Artwork-Einträge im temporären OSD-Cache; manuelles Neuladen mit Blau. **Kein** Polling.
- Zur Laufzeit bleiben fehlendes TVScraper-Plugin und ein leerer Metadatensatz unkritisch. Eine echte Darstellung mit Ausgabeplugin auf dem yaVDR ist noch **nicht getestet**. Die CI prüft nur Kompilierung unter 2.8.3/2.8.4 sowie JPEG/PNG-Decoding.

Quellvertrag: [TVScraper Upstream-Service-Header](https://github.com/MarkusEh/vdr-plugin-tvscraper/blob/2e63f40aff747f6dd8786aa8c2c7a4ef65cd5f08/services.h), mit GPL-Provenienz im Repo. Die Runtime-ABI-Kompatibilität eines abweichenden lokal installierten TVScraper-Builds muss später am VDR geprüft werden.

## EPG-Timeline – verbindliche Webfrontend-Vorlage (23.11.2026)

Die Nutzerentscheidung ist **kein neuer EPG-Entwurf**: Die bestehende EPG-Zeitleiste des VDR-Suite-Webfrontends ist die Vorlage. Die Implementierung basiert auf `web/frontend/app.js` (`renderEpgTimeView`, `epgTimelineDisplayBounds`, `epgEventPositionForBounds`) und `web/frontend/style.css` (`epg-time-grid`, `epg-time-row`, `epg-now-line`).

**Aktuell programmiert:** horizontale Zeitachse oben mit Kanalspalte links; zeitlich proportionale Sendungsblöcke; orange Jetzt-Markierung; blau markierte Auswahl; direkt aus VDR stammende Programmtexte; selbstständig nachgeführtes Sender-/Zeitfenster ohne sichtbaren Scrollbalken; optionaler vertikaler Zeitachsenmodus und Live-/Jetzt-/Nächste-Listen; native Detailansicht; Rückkehr zu Suite-Home. Das Frontend zeigt 24 Stunden als sehr breite scrollbare Zeitachse (2-Stunden-Markierungen, 15 Sender pro Seite). Das native TV-OSD nutzt dasselbe 24-Stunden-Paging in **lesbaren Vier-Stunden-Ausschnitten** mit 30-Minuten-Ticks und sieben sichtbaren Sendern. Das ist die Anpassung an Fernbedienung und Betrachtungsabstand, keine neue Designsprache.

**Noch ausstehend:** pixel- und artworkbezogene TV-Abnahme, SVG-Logo-Dekodierung, dynamische Echtzeitupdates sowie die optisch durchgängige VDR-Skin der tieferen Menüs. Lokale PNG-/JPEG-Logos, TVScraper-EPG-Artwork, Timer-Erstellung mit Bestätigung und Kanalgruppenfilter sind implementiert, aber nicht auf dem realen Gerät abgenommen. Die Webfrontend-Funktionen werden nicht als vollständig portiert ausgegeben. Kein HTTP und keine Public API v1 für VDR-eigene EPG-Daten.

## EPG-Vervollständigung 0.5.0 – native Funktionen, keine API v1

- **Senderlogos**: `logo_locator.h` verwendet dieselben nachgewiesenen Dateiverzeichnisse und Namen-/Qualitätsvarianten wie die VDR-Suite-Frontend-Asset-Auslieferung. Unterstützt werden lokal vorhandene PNG-/JPEG-Logos, mit Fallback auf Sendernummer und -name; SVG wird derzeit nicht dekodiert. Der C++-Headless-Test prüft Kandidaten, Varianten, fehlende Dateien und ungültige Dateinamen.
- **EPG-Artwork**: Der `tvscraper`-Service `GetScraperVideo` wird mit dem unter VDR-`LOCK_SCHEDULES_READ` neu aufgelösten `cEvent` aufgerufen. Kein VDR-`cEvent`-Zeiger entkommt dem Lock; nur der lokale Bildpfad wird kopiert, und das Bild wird anschließend ohne Lock dekodiert. Maximal zwölf zuletzt betrachtete Eventbilder werden im RAM gehalten. Ohne Plugin/Bild bleiben Programminformationen unverändert sichtbar.
- **Kanalgruppen**: VDR-Gruppen aus `cChannel::GroupSep()`; Taste `0` wechselt den Filter. Wie im Webfrontend werden alle Sender und die vorhandenen Gruppennamen angeboten. Das lokale `Timeline`-Modell hält die unfiltrierten Daten als Snapshots und kopiert die sichtbare Gruppe. Headless-Regressionstest für Gruppenfolge und Fokus.
- **Timer**: In der EPG-Detailansicht `Rot`/`Record` und anschließendes `OK` zur Bestätigung. Vor dem Schreiben wird das gewählte Ereignis über Sendernummer, Event-ID und Startzeit gegen die **aktuellen** VDR-Schedules geprüft. `cTimers` erstellt den Timer direkt mit den nativen VDR-Methoden, VDR-Timer-Defaults, doppelten Timerprüfungen und `HandleRemoteTimerModifications` bei Peer-Konfiguration. Fehler und Erfolgs-Readback bleiben in der Detailansicht sichtbar. Keine eigene Timertabelle oder HTTP-Schnittstelle.
- **Noch offen**: Echte Timer-Readback-/Remote-Peer- und Bild-/Fernbedienungsabnahme am yaVDR mit Ausgabeplugin sowie reine SVG-Dateien. Erfolgreiche CI-Builds allein belegen keine reale Bildausgabe oder Timeranlage.

## Aufnahmen 2.0 – Fernbedienung und native Preview (24.11.2026)

**Verbindliche Darstellung:** Eigenständige Aufnahmen-Kachelansicht im **VDR-Suite-Webfrontend-Design**. Links die zusammenklappbare Suite-Sidebar; im Hauptbereich Ordner/Genre/Alle als umschaltbare Reiter sowie Cover-Kacheln; oben rechts optional ein kleines Live-TV-Bild. Die Ordneransicht ist der Startmodus. Keine neue Designvariante.

**Daten und Navigation:**
- Aufnahmen werden ausschließlich aus VDR-`cRecordings` gelesen; Unterordner aus dem VDR-Aufnahmenamen, Titel aus `cRecording::BaseName()`. Kein alternativer Index und kein Dateisystem-Scan.
- TVScraper über den lokalen VDR-`GetScraperVideo`-Service: Film-/Serienmetadaten und Genrezuordnung. Mehrere Genres je Aufnahme zulässig; eine Aufnahme wird dabei nicht verschoben oder dupliziert. Ohne TVScraper fällt der Reiter „Genre“ auf „Ohne Genre“ zurück. Genreanfragen werden beim erstmaligen Genreaufruf gemacht und danach pro Dateinamen zwischengespeichert.
- `recording_browser.h` kapselt Ordner-/Genre-/Alle-Filter, Auswahl, Paging und Datum-/Namenssortierung, ohne VDR-Pointer. Ein reiner C++-Test deckt mehrstufige Ordner, mehrere Genres, die Sortierung und das 4×3-Kachelgitter ab.

**Gewohnte Bedienung:** `Rot` von Home öffnet Aufnahmen; `Grün` EPG; `Gelb`/`Info` öffnet die Informationen zur fokussierten Home-Sendung bzw. Aufnahme; `Blau` Timer. In der Aufnahmenansicht: Pfeile/OK, `Rot` VDR-Wiedergabe, `Grün`/`0` Sortierung, `Blau`/`Info` Metadaten und `Gelb` Löschbestätigung. `Zurück` geht zum übergeordneten Ordner/Genre-Wurzel oder ins Home. Falls eine Aufnahme gerade läuft bzw. bearbeitet wird, wird der aufwendige Löschfall durch die native VDR-Aufnahmenverwaltung bearbeitet.

**Live-TV:** `cDevice::CanScaleVideo()` liefert die tatsächliche darstellbare Zielgröße. Bei Unterstützung verkleinert `ScaleVideo()` **das vorhandene** Fernsehbild; darüber liegt ein transparentes Loch im TrueColor-OSD. `ScaleVideo(cRect::Null)` setzt das normale Vollbild wieder ein beim Schließen, beim Wechsel in andere Ansichten und vor Wiedergabe, auch bei Destruktion. Bei fehlender Funktion oder Replay erscheint ein klarer Text-Fallback. Kein Eingriff in das Ausgabeplugin, keine zweite Videoquelle.

**Abnahme noch offen:** VDR-Laufzeitprobe mit echtem TVScraper, Genreauflösung auf größeren Bibliotheken, Lösch-/Replay-Verhalten sowie Fähigkeit des installierten Ausgabeplugins zur Videoverkleinerung. Ein CI-Build gegen VDR-Header allein belegt keine reale Bildausgabe.

## Gemeinsame Einstellungen (0.7.0, 24.11.2026)

Anstelle des früheren direkten Sprungs zu `kSetup` öffnet die Suite-Sidebar jetzt ein Dashboard in derselben dunklen Designsprache. Die sechs Kategorien sind **VDR**, **VDR-Suite**, **Plugins**, **TV-Oberfläche**, **Benutzer & Geräte** und **System**. VDR und Plugins bleiben in ihren Originalmenüs; Suite-Core-/Agent-Daten behalten ihre vorhandene Autorität. Die lokale Mini-Live-TV-Vorschau wird als erste echte Suite-OSD-Option mit `SetupStore` im VDR-Plugin-Namespace gespeichert. Die Bereiche Suite-Core und Benutzer/Geräte sind vorerst bewusst als Informationen statt falscher editierbarer Felder dargestellt. Die nächste Integrationsstufe muss zunächst reale lokale Core-/Agent-Verträge nachweisen. Details und Abnahme: [Settings-Vertrag](settings-integration.md).

## Core-Verwaltung 0.8.0

Ergänzend zum vereinheitlichten VDR- und Suite-Menü bietet die native TV-Oberfläche einen vorhandenen Human-Account-Login mit verdecktem Passwortfeld. Backend-/Media-Tools-, Konto- und Device-Aktionen verwenden die bestehenden Core-HTTP-Owner und dessen CSRF-/ETag-/Grant-Verträge; VDR-eigene EPG-, Timer- und Aufnahmedaten bleiben weiterhin lokal. Diese Erweiterung ändert die freigegebene Gestaltung nicht. Noch nicht umgesetzt sind vollständige Konto-/Device-Grants, Kopplungsfreigaben und beliebige weitere Backend-/Addon-Einstellungen. Details: [Core-Verwaltung](settings-core-administration.md).

## Suite-Skin 0.9.0: OK / Info bei Live-TV und Wiedergabe (24.11.2026)

Die mit dem Nutzer abgestimmten Mockups führen zu drei getrennten nativen Bedienflächen:

1. **OK im Live-TV**: Die VDR-`cSkinDisplayChannel`-Einblendung zeigt den Sender, die aktuelle und folgende Sendung samt Uhrzeiten, Programmfortschritt, Metadaten und lokaler TVScraper-Fanart. Das TV-Bild bleibt Eigentum des Ausgabeplugins.
2. **OK bei laufender Aufnahme**: `cSkinDisplayReplay` zeichnet eine untere VDR-Suite-Wiedergabeleiste mit Titel, Position/Gesamtdauer, Wiedergabemodus, Metadaten und Fanart. Seit 0.9.34-dev zeichnet der native `cProgressBar` auch Schnittmarken, ausgewählte Schnittbereiche, die aktuelle Marke und Aufnahmefehler in Frame-Einheiten. Die Daten und Schnittaktionen bleiben beim VDR-Replay-Control; keine eigene Schnittlogik. Ein synthetischer nativer OSD-Pixeltest prüft Marken und deren Entfernung; echte TV-/Fernbedienungsabnahme bleibt offen. Erneutes OK wird wie gewohnt vom VDR-Replay-Control verarbeitet.
3. **Info bei einer Suite-Aufnahme**: Im Suite-Aufnahmenbrowser oder Home öffnet die Auswahl eine vollflächige native Detailansicht mit Fanart, Poster und TVScraper-Metadaten. Bei Wiedergaben, die aus diesen Suite-Menüs gestartet wurden, verwendet die erweiterte VDR-`cReplayControl`-Klasse deren `GetInfo()`-Einstieg, um die entsprechende Infoansicht während des Abspielens zu öffnen.

Alle Bilddateien werden nur aus dem lokalen TVScraper-Cache gelesen. Pfade und Metadaten werden aus dem VDR-Service kopiert, solange die VDR-Quellzeiger gültig sind; JPEG-/PNG-Dekodierung geschieht über den vorhandenen Artwork-Decoder. Fehlende Fanart verhindert weder Senderinformation noch Wiedergabe. **Kein neuer Streamplayer, HTTP-EPG-Client oder API-v1-Zwang.**

**Offene Abnahme:** Die neue Skin muss über VDRs OSD-Einstellungen ausgewählt werden; sie wird nicht ungefragt als Standard gesetzt. Native VDR-Menüs, Lautstärke, Audio/Spuren und Meldungen fallen derzeit auf eine vorhandene VDR-Skin zurück. TVScraper-ABI, Fanart-Darstellung, VDR-Rückkehr, Tastennavigation und Ausgabeplugin werden erst auf realem yaVDR abgenommen; ein grüner CI-Build ist hierfür kein Ersatz.


## Korrektur nach TV-Abnahme (26.11.2026)

Home nutzt denselben nativen ScaleVideo-Pfad wie der Aufnahmenbrowser: oben rechts ein 16:9-Fenster, keine zweite Videoquelle, und Rücksetzen beim Wechsel in Details/andere Ansichten sowie beim Schließen. Beide Ansichten respektieren die vorhandene LivePreview-Einstellung. Logos werden mit einer opaken dunklen Unterlage alpha-komponiert; der Home-Hintergrund und die Kanalinfo-Leiste sind deckend. Ein TV-Test der Home-Geometrie und der Rückkehr zur Vollbildausgabe bleibt erforderlich.

## TV-Home 0.9.7 (26.11.2026)

Nutzerreferenz: sieben mobile Webfrontend-Screenshots (Home, Jetzt/Danach, Weiterschauen, Serien, Genres/Ordner, Neu aufgenommen, Empfehlungen, zuletzt angesehen). Quellvorlage `hotzenplotz5/vdr-suite@52c67da2c74a2757785ded3eb3bccecc703756ce`, `web/frontend/home-live-hero.js` und `home-recording-discovery.js`. Die Palette übernimmt dunkle Flächen, helle Logo-Matten, Weiß und sparsame blaue Akzente. Native Linienicons, vertikal fokussierte Reihen mit Portrait-Artwork, native TV-Vorschau, neueste Aufnahmen und Timer aus dem gewählten Event. Die Daten stammen aus dem bestehenden lokalen VDR/TVScraper, nicht einer zweiten Datenbank. Die restlichen Discovery-/History-Reihen benötigen die bestehenden Core-Owner und werden nicht durch erfundene Daten ersetzt. Der native klassische Menüeintrag bleibt unabhängig vom Remapping erreichbar. Hardwareabnahme offen.

### Standard-Hauptmenü ohne VDR-Patch

VDR 2.8.3 verarbeitet `kMenu` vor Plugin-`ProcessKey`; `User0` bis `User9` werden dagegen über `KeyMacros` verarbeitet und `@suiteosd` öffnet `MainMenuAction`. Eine freie User-Taste in `keymacros.conf` auf `@suiteosd` legen und die physische Menu-Zuordnung in `remote.conf` auf genau diese User-Taste umbenennen. Keine bestehende fremde User-Taste überschreiben; Originaldateien vor dem Wechsel sichern. Der neue Sidebar-Eintrag **VDR-Menü** stellt den klassischen Einstieg über den unveränderten `kMenu` bereit. Zurück schließt Home; erneutes physisches Menu öffnet Home neu. Die Änderung ist eine Host-Konfiguration, keine automatische Paketmutation.

## Hardware-Feedback 26.11.2026

Die native Video-Geometrie des Aufnahmenbrowsers war auf dem TV erfolgreich. Home und Sammlungen nutzen nun dieselbe rechte Vorschaufläche und halten sie auch beim Wechsel der Reihen. Die linke Fläche zeigt fünf Karten; der Browser nutzt zwei statt drei Reihen mit höherem Posterbereich. Die Anmelde-/Genre-/Ordner-Reihen belegen weniger Höhe. Die interaktive Detailseite markiert den Einstieg in die Cast-Navigation explizit. Die passive VDR-Aufnahmeinfo kann weiterhin keine eigenen Tasten verarbeiten. Cover und manuelle Core-Metadatenzuordnungen sind noch nicht vollständig portiert. Keine Änderungen an Menü-Tastenbelegung, Ausgabeplugin oder Boot-Konfiguration. Hardwaretest ausstehend.

## Freigegebener Cinematic-Home-Entwurf (26.11.2026)

Explizit bestätigte letzte TV-Ansicht: 16:9, dunkles Blau, gleich große 2:3-Portrait-Kacheln (auch im Fokus), sechs Spalten und drei sichtbare Reihen. Jetzt, Als nächstes, Neu aufgenommen zuerst, weitere vorhandene Reihen vertikal navigierbar. Dezente abgerundete Rahmen/Schatten, cyanfarbener Fokus ohne Größenänderung; keine Senderlogos auf Aufnahmen. Die einklappbare Sidebar bleibt erhalten. Native Live-TV-Vorschau oben rechts zeigt ausschließlich den eingeschalteten Sender; darunter eine separate Fokuskarte mit TVScraper-Landscape-Fanart, Titel, Sender, Sendezeit, Gesamtdauer, Restzeit bei laufenden Ereignissen, Kurzbeschreibung. Fehlende Daten nicht erfinden. Fokusmetadaten werden erst nach kurzem Verweilen über vorhandene VDR-/TVScraper-Schnittstellen geladen, begrenzt im RAM gehalten; keine API-/Playeränderung. Hardwareabnahme noch offen.

Die Poster werden proportional mittig beschnitten und im Cache mit einem opaken unteren Textverlauf vorbereitet; keine Verzerrung und keine transparenten Bildbereiche zur Live-Video-Ebene. Restzeit und Live-Fortschritt basieren auf dem lokalen Zeitwert und den VDR-Ereignisgrenzen; die Minutenanzeige wird im nativen OSD-Leerlauf aktualisiert. Navigation, Seitengröße und abweichende Kernfunktionen bleiben beim jeweiligen vorhandenen Owner.

## Größere Home-Kacheln (26.11.2026)

Auf Maintainer-Wunsch fünf gleich große 2:3-Kacheln je Reihe statt sechs (160 × 240 statt 132 × 198 logische Einheiten); horizontaler Abstand 20 statt 36, bei ausgeklappter Sidebar weiterhin 14. Zwei vollständige Reihen sind gleichzeitig sichtbar; alle weiteren bleiben vertikal per Fernbedienung erreichbar. Die native Live-TV-/Fokusfläche und die Bildproportionen bleiben unverändert. Der echte TV-Test steht aus.

## Drei Reihen mit weichem Scrollen (27.11.2026)

Neuere Maintainer-Freigabe ersetzt die Zwei-Reihen-Geometrie: fünf gleich große 2:3-Poster (140 × 210 logische Einheiten) in genau drei vollständig sichtbaren Rails. Der vertikale Ausschnitt reicht von 82 bis 850 der 900 logischen OSD-Einheiten und skaliert mit dem realen OSD. Erst beim Verlassen des sichtbaren Ausschnitts wird eine weitere Reihe mit einer 240-ms-Smoothstep-Animation über einen nativen Pixmap-DrawPort eingefahren. Kopfzeile, Sidebar, Live-TV und Detailpanel bleiben stehen. Bei fehlender Pixmap-Unterstützung bleibt die direkte Navigation verfügbar. Daten, Reihenfolge, horizontales Paging und Aktionen bleiben unverändert. Hardware-/Frameratenabnahme offen.

## Home-Feedback 27.11.2026 – Live-TV-Hero und sechs Poster

Die erste scrollbare Reihe ist Live-TV mit dem vorherigen und nächsten VDR-Sender, mittig dem tatsächlich laufenden Bild sowie Jetzt/Danach. Links/Rechts fokussiert die drei Karten; OK auf einem Nachbarsender schaltet nativ um, OK in der Mitte kehrt ins Vollbild zurück. Beim Scrollen aus der ersten Reihe wird die native Videoebene zurückgesetzt; drei Poster-Rails bleiben sichtbar. Rechts bleibt die fokussierte Detailkarte. Sechs gleich große 2:3-Poster (136 × 204, Überschrift 38 logische Einheiten) im normalen Zustand, fünf bei ausgeklappter Sidebar (kein Überdecken der Detailkarte). Sichtbare Public-v1-Aufnahmen laden Metadatendetail und bevorzugtes Artwork asynchron ohne OK; vorhandener lokaler TVScraper nur nach exakter nativer Identitätsauflösung. Keine neue API oder Berechtigung. Hardware-/Performanceabnahme offen.

## Vollbild-Dashboard (27.11.2026)

SuiteOSD belegt als eigener Menü-Owner die vollständige vom primären Ausgabegerät gemeldete OSD-Fläche ab (0,0), nicht die normale VDR-Menüfläche mit Overscan-/Sicherheitsrand. Die bestätigte Geometrie von sechs Postern, drei Rails und Live-Hero bleibt proportional erhalten. Das Video ist nur in der ausdrücklich vorgesehenen Vorschaufläche sichtbar; beim Herausscrollen wird die native Skalierung zurückgesetzt und die gesamte OSD-Fläche bleibt opak. Keine Änderung an Setup.OSDLeft/Top/Width/Height, anderen Skins, VDR-Core oder Ausgabeplugin. Bei nicht gemeldeter Ausgabegröße bleibt die vorhandene VDR-Menügeometrie als Fallback. Reale Randfreiheit auf dem TV noch zu prüfen.

## Aufnahmekarten ohne Datum (27.11.2026)

Aufnahmeposter zeigen Titel bzw. Episodentitel ohne Aufnahmedatum oder generischen Untertitel; Fortschrittsangaben bei Wiedergabe-Historie bleiben funktional erhalten. Ohne zusätzliche Zeile sitzt der Titel näher am unteren Rand. Die sechs Karten, drei Rails, Live-Hero, EPG-Zeiten und Detailpanel bleiben unverändert.

## Durchlaufendes Live-TV-Senderkarussell (27.11.2026)

Links/Rechts blättert über die vollständige vorhandene VDR-Kanalliste mit Wrap, die Auswahl steht stets mittig, Nachbarn und Jetzt/Danach folgen ihr. Die Auswahl startet analog zum Webfrontend keine Wiedergabe. OK öffnet den ausgewählten Sender im Vollbild; bei einem nicht eingeschalteten Sender zeigt der Vorschauplatz Logo und OK-Hinweis statt eines falschen Live-Bilds. Hoch im ersten Rail öffnet die Sidebar (Links ist für das Karussell reserviert); Rechts zurück, Runter zu den Rails. Einzelne Schritte erhalten eine kurze horizontale native Pixmap-Animation, Tastenwiederholung und fehlende Pixmap-Unterstützung nutzen den direkten Wechsel. Das restliche Layout und die Cache-/API-Architektur bleiben unverändert. Reale TV-Abnahme offen.

## Maintainer-Bestätigung 07.12.2026

Die vorhandene linke einklappbare Icon-Sidebar einschließlich Fokus, Beschriftungen und Bedienpfaden bleibt verbindlich erhalten. Webfrontend-Parität betrifft die Inhalte, Reihenfolge, Daten und mediengerechte Darstellung der Rails; keine Ablösung der nativen Sidebar durch Web-Navigation. Das bestehende 16:9-Layout und die native Live-TV-Vorschau bleiben Grundlage.

## Historische Maintainer-Entscheidung 07.12.2026 – Musik und Bilder (Home-Ausschluss am 10.12.2026 abgelöst)

Musik und Bilder gehören ausschließlich als eigene Einstiege in die linke Sidebar, nicht als Home-Rails. Keine Album-, Favoriten-, Playlist-, Musikgenre-, Hörverlaufs- oder Bilder-entdecken-Rail in SuiteOSD. Musik startet das installierte native `mp3`-Plugin über den vorhandenen VDR-Plugin-Menü-Handoff; Bilder behalten die bereits freigegebene native Galerie auf Basis der bestehenden `image_next`-Services. Kein zweiter Player, Katalog, Decoder oder API-Readback für diese Home-Inhalte. Die Webfrontend-Rails bleiben davon unberührt. Die Sidebar enthält alle bisherigen Einträge, ergänzt um Musik; die Zeilenabstände werden an 14 Einträge angepasst. Reale Menüübergabe und Rückkehr am TV noch zu prüfen.

### Senderprogramm (0.9.35-dev)

Gelb auf dem fokussierten Live-TV-Hero öffnet das Programm genau dieses Senders ohne Umschalten. Der sechste EPG-Modus verwendet dieselbe Ansicht. Grün/Gelb wechseln lokale Kalendertage bis zum letzten vorhandenen nativen Event, Pfeile oben/unten wählen Sendungen, links/rechts Sender, Blau wechselt die Ansicht, OK/Info Details, Rot/Record die vorhandene native Timerbestätigung. Zurück erhält bei direktem Einstieg den Hero-Fokus. Nur der ausgewählte Sender wird über den gesamten EPG-Zeitraum gelesen; sichtbare Landscape-Bilder und fokussiertes Fanart verwenden die vorhandene begrenzte NativeHomeCache-Queue und TVScraper, mit Senderlogo-Fallback. Keine neue API oder zweite Programmdatenbank. Unit-/CI-/TV-Abnahme separat.

## ZAP.3 – Live-Hero-Vorschau (10.12.2026)

Die beauftragte native Vorschau ersetzt die frühere reine Logo-Auswahl bei aktiver LivePreview und skalierbarem Live-Video: Links/Rechts wählt zirkulär, nach kurzer Ruhe schaltet VDR den gewählten Kanal tatsächlich ein und Home bleibt offen. OK zeigt Vollbild. Bei fehlender Vorschau-Unterstützung bleibt die bestehende Auswahl mit OK erhalten. EPG-Browsing schaltet weiterhin nicht automatisch um. Nachbarlogos, Sidebar, Rails, Mute-Owner und Video-Geometrie unverändert. Reale TV-Abnahme einschließlich Ton und kontinuierlicher Bewegung noch offen.

## Maintainer-Entscheidung 10.12.2026 – zusätzliche Music- und Image-Home-Rails

Die bisherige Ausnahme wird nur für Home-Rails revidiert. Alle vorhandenen Rails, beide Sidebar-Einstiege, Galerie, freigegebene Geometrie, Fokus, Scrollanimationen, native Live-Vorschau und Detailansichten bleiben erhalten. Reihenfolge gemäß Web-Home: zusätzliche Musikbereiche nach bestehender Discovery, Bilder danach. Musikcover quadratisch, Foto-Discovery im Web 4:3; mediengerechte Bildflächen statt erzwungener Filmposter. Konkrete Inhaltskarten adressieren ihre nachgewiesene Identität, keine generische Menüaktion als Ersatz für exakte Auswahl. Native mp3-/image_next-Owner, bestehende Cache-/Worker-Grenzen, vorhandene Berechtigungen und lokale Wiedergabegrenze bleiben verbindlich. Siehe [HOME.MEDIA](home-media-integration.md); Umsetzung und Abnahme offen.
