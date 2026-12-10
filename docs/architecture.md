# Suite-OSD – Architekturentwurf (OSD.0)

Stand: 2026-12-07 · Verbindliche Produktgrenze gemäß [AGENTS.md](../AGENTS.md#5-native-architektur-public-api-v1-und-geräte-pairing); Implementierungs- und Hardwareabnahme separat.

## Ziel und Nichtziele

SuiteOSD ist die native, mit Fernbedienung bedienbare TV-Oberfläche des **lokalen VDR**. VDR und sein vorhandener Video-/Audio-Ausgabeprovider bleiben Eigentümer von Wiedergabe und Geräteausgabe. SuiteOSD ist kein eigener Ausgabeprovider und nicht auf einen bestimmten Provider beschränkt. Es darf `vaapivideo` nicht forken, patchen oder dessen Geräte- und Ausgabeverwaltung übernehmen.

Funktionale und optische Parität zum Webfrontend ist das Ziel, nicht die technische Kopie des Webfrontend-Transports. Ein lokaler oder entfernter Suite-Core-Daemon darf die Suite-eigenen Daten und Dienste bereitstellen; das lokale VDR-Gerät bleibt der einzige Wiedergabe- und native Aktionskontext von SuiteOSD. Remote-Live-TV, Remote-Aufnahmewiedergabe, Remote-Timerverwaltung und vollständige Integration aller Public-v1-Routen sind keine Entwicklungsziele.

**Nichtziel:** vorhandene HTML-Seiten 1:1 im VDR-OSD ausführen, einen eigenen Decoder/Browser/Transcoder implementieren, VDR-Suite-Backend oder HbbTV-Komponenten extrahieren, neue Authentisierungs- und Aktivierungsregeln einführen.

## Zuständigkeiten

| Komponente | Zuständigkeit | Nicht zuständig für |
| --- | --- | --- |
| VDR | Kanal-/Timer-/Aufnahmesteuerung, Plugin-Lebenszyklus, Fernbedienungsereignisse, OSD-API | Suite-spezifisches Addon-Geschäftsmodell |
| `vdr-plugin-suiteosd` | TV-Navigation, Skin, Menüs, OSD-State, Aufruf bestehender Funktionen/Plugins | Speicherung und Entscheidung über Produktivrechte |
| VDR-Suite Core / Agent | Gemeinsame Suche, Metadaten, Artwork, Mitwirkende, Serienzuordnung, Empfehlungen und Historie über bestehende Public API v1/SSE | Lokale VDR-Kanäle, EPG, Timer, Aufnahmeaktionen und epgsearch-Suchtimer |
| Lokale VDR-Plugins | epgsearch: Suchtimer; mp3: Musik; image_next: Galerie, Bilder und Diashow; osdteletext: Teletext | Parallele Suite-Geschäftslogik |
| VDR-SuiteBridge / vorhandene Plugins | Bestehende VDR-Integration und bereits implementierte Transport-/Session-Verträge | Neues paralleles Suite-Backend |
| `vaapivideo` oder anderes Ausgabeplugin | Video, Audio, OSD-Ausgabe auf HDMI | Suite-Menü- oder Addon-Logik |
| `vdr-plugin-web` + `cefbrowser` + `remotetranscode` | Bestehende HbbTV-Sitzung und Wiedergabe | Suite-eigene Browser-Neuimplementierung |

Die Planung führt **keine neue Public-API-Route, Authentisierungsmethode oder generische C++-Addon-ABI** ein. Erweiterungen müssen sich an den tatsächlichen vorhandenen APIs und der VDR-API orientieren; die dazu nötige Paritätsanalyse findet vor dem jeweiligen Slice statt.

## Anbindung und Ablauf

```text
IR/Fernbedienung -> VDR key events
                  -> suiteosd (cOsdMenu / cOsdObject, später cSkin)
                     |         |
                     |         +--> lokaler VDR (Kanäle, EPG, Timer, Aufnahmen, Replay, Schnitt)
                     |         +--> lokale Plugins (epgsearch, Teletext, HbbTV, mp3, image_next)
                     +--> Public API v1 / SSE nur für Suite-eigene Funktionen
                                              |
                                    Suite Core / Backend-Agent (lokal oder entfernt)
OSD frame -> VDR cOsdProvider -> vaapivideo oder anderes Ausgabeplugin -> HDMI
```

**Skin ≠ ganze Anwendung:** Eine `cSkin`-Implementierung kann Standard-VDR-Oberflächen zeichnen. Suite-Startbildschirm, Addon-Ansichten, Auswahl-/Navigationsmodelle und die Übergabe an fremde Plugins benötigen zusätzlich eigene Menüs/OSD-Objekte und bewusste Zustandsübergänge.

**Ausgabeplugin-Unabhängigkeit:** Keine Includes, Bibliotheken, gerätespezifischen Patches oder internen Methoden aus `vaapivideo`. Die tatsächlichen Darstellungsmöglichkeiten (TrueColor, Auflösung, Bilder) sind zur Laufzeit über VDR zu bestimmen. Bei einem schwächeren OSD-Provider muss die Kernbedienbarkeit erhalten bleiben; nicht unterstützte Effekte werden weggelassen.

## Renderwege: nativer Standard und möglicher GPU-Pfad (25.11.2026)

**Verbindliche Entscheidung:** Die native VDR-OSD-API bleibt der produktive Standard und der langfristig erhaltene Rückfallweg. Sie darf durch eine mögliche spätere GPU-/Web-UI-Darstellung weder ersetzt noch zur zweiten Wahl mit reduzierter Bedienbarkeit degradiert werden. Das Suite-OSD muss ohne CEF, DMA-BUF-Import oder spezielle Ausgabeplugin-Patches nutzbar bleiben.

**Standard / dauerhaft unterstützter Fallback (bestehende Architektur):**

```text
VDR-Suite / suiteosd (native Menüs, cSkin, cOsdObject)
    -> VDR-OSD-API (TrueColor-/ARGB-Flächen, sofern unterstützt)
    -> aktiver VDR-OSD-Provider / Ausgabeplugin
    -> gerätespezifische Ausgabe und Bildkomposition -> TV
```

Die im Ideendiagramm genannte Abfolge „ARGB Bitmap → vaapivideo → DRM Overlay“ ist **schematisch**: Ob und wie ein konkretes Ausgabeplugin das OSD per DRM-Plane, GPU-Komposition oder anderem Mechanismus ausgibt, ist eine Implementierungs- und Hardwarefrage. Daraus ergibt sich **kein** verifizierter generischer DRM-Overlay-Vertrag. Der bestehende TrueColor-Fallback auf andere VDR-Skins bei nicht unterstützten 32-Bit-Flächen bleibt unabhängig davon erhalten.

**Optionale zukünftige Alternative, ausdrücklich nicht implementiert:**

```text
CEF / andere Web-UI (optionaler Renderer)
    -> GPU-Textur bzw. DMA-BUF (zu spezifizierender Übergabevertrag)
    -> dafür nachweislich kompatibler Video-/OSD-Renderer
    -> Bildkomposition / TV
       \-> bei fehlender Unterstützung oder Fehler: natives VDR-OSD
```

Eine direkte Übergabe von GPU-Texturen oder DMA-BUF an `vaapivideo` ist **weder nachgewiesen noch Bestandteil** der Suite-OSD-Integration. Möglicherweise wären Erweiterungen oder ein separater Kompositionspfad nötig; daraus entsteht kein Auftrag zum Fork oder Patch von `vaapivideo`. Auch ein möglicher Geschwindigkeitsgewinn oder flüssigere Animationen ist derzeit nur eine Hypothese, keine Messung. Die bestehende HbbTV-/CEFBrowser-Kette wird dadurch nicht verändert.

**Voraussetzungen vor einer späteren Entscheidung:** Konkrete Schnittstellen- und Ownership-Prüfung (Textur-/DMA-BUF-Import, Synchronisation, Format/Stride/Modifier, Alpha/Scaling, Lifetime), Fernbedienungsfokus, Rückkehr zu Live-TV, Hardwarekompatibilität sowie vergleichende Messungen von Framerate, CPU-/GPU-Last und Latenz. Erst wenn ein optionaler GPU-Pfad ausdrücklich beauftragt und am Zielsystem nachgewiesen ist, könnte eine konfigurierbare Auswahl mit automatischem Rückfall auf das native OSD entstehen. Keine Pflichtabhängigkeit für andere VDR-Skins oder Ausgabeplugins.

## Medien und OSD-Handoff

- **Live-TV/EPG/Timer/Aufnahmen:** Direkt aus VDR über die vorhandenen Kern-Schnittstellen und Menü-/Wiedergabemechanismen; kein Public-API-v1-Umweg. Das Webfrontend bleibt gestalterische und funktionale Paritätsreferenz.
- **Teletext:** Bestehendes Teletext-Plugin verwenden, keine zweite Teletext-Engine bauen. Exakte Plugin-ID, Menü-/Service-Aufruf und Zurück-Verhalten gegen installierte Version nachweisen.
- **HbbTV:** Bestehende Kette `vdr-plugin-web` / `cefbrowser` / `remotetranscode` beibehalten. Ein Start aus Suite-OSD benötigt einen belegten Plugin-/Suite-Aufruf und klare Übergabe von Fokus, Farbtasten/Zurück, Browserbild und Medienausgabe. Kein Versprechen paralleler OSD-Renderer oder direkter Einbettung eines CEF-Fensters. Nach Ende Fokus/Live-TV zurückgeben. Falls das Ausgabeplugin für OSD-/Videohandoff spezielle Grenzen setzt, müssen diese gesondert am realen VDR getestet werden.
- **Bilder und Musik:** Die vorhandene Galerie mit Raster/Karussell verwendet die nativen image_next-Services und dessen Player; Musik startet das native mp3-Menü. Beide Sidebar-Einstiege bleiben erhalten; die Maintainer-Entscheidung vom 10.12.2026 erweitert Home zusätzlich um die tatsächlichen Web-Rails gemäß [HOME.MEDIA](home-media-integration.md). Native Wiedergabe-Owner bleiben unverändert. Reale Plugin-/TV-Abnahme bleibt separat.
- **Media Tools:** Zurückgestellt bis zur ausdrücklichen erneuten Freigabe; keine Sidebar-, Job- oder Einstellungsoberfläche im SuiteOSD. Core/Webfrontend und gespeicherte Einstellungen bleiben unverändert.
- **Suchtimer:** Gehören zum lokalen VDR-Plugin `epgsearch` (nicht zum VDR-Kern). Das Suite-OSD startet dessen vorhandene native Oberfläche: bevorzugt `epgsearchonly` (direktes Suchmenü, sofern installiert), andernfalls den direkten nativen `Epgsearch-searchmenu-v1.0`-Dienst des lokalen epgsearch, mit dessen normalem Hauptmenü als Fallback. Gelb bei fokussiertem Timer-/Suchtimer-Sidebar-Eintrag öffnet `Epgsearch-conflictmenu-v1.0`. VDRs Hauptschleife schließt Home vor Erstellung des Plugin-Menüs; epgsearch bleibt Owner von Vorschau und Konfliktberechnung. Änderungen erfolgen im Plugin; keine HTTP-/Public-API-v1-Schicht oder zweite Suchtimer-Verwaltung.
- **Suite-eigene Funktionen:** Bestehende Public API v1 und SSE für zentrale Suche, kanonische Metadaten/Artwork, Empfehlungen und Historie verwenden; native VDR-Aktionen bleiben unabhängig vom Core verfügbar. Keine HTTP-Migration der lokalen Timer-, Suchtimer- oder Aufnahmebearbeitung.

## Sitzungen, Rechte und Ereignisse

- Jede mutierende Aktion bleibt bei ihrem existierenden autoritativen VDR-/Suite-Service, mit vorhandener Autorisierung und Ergebnisprüfung. Ein Menüeintrag oder Addon-Metadatum gewährt niemals Rechte. Keine stillen zusätzlichen Gates.
- Suite-Funktionen nutzen den bestehenden Geräte-Pairing-Vertrag mit dauerhaft gespeicherten Credentials, konfigurierbarer Core-URL und Rechtevergabe im Webfrontend; keine Human-Loginmaske. Native VDR-Funktionen benötigen keinen Suite-Login. Bestehende Autorisierung bleibt unverändert.
- Bei asynchronen Suite-Aktionen Push/SSE vor Polling. Ein initialer Snapshot und ein Reconnect-Readback dürfen sinnvoll sein; keine Status-Polling-Schleifen ohne Freigabe.
- Bei fehlender Suite-Verbindung native VDR-Funktionen weiterhin bedienen, zuletzt erfolgreiche reine Lesedaten nicht ungefragt vernichten und echte Mutationsfehler pro Aktion anzeigen.
- Plugin-Lebenszyklus und Sperrgrenzen: Menü öffnen, verlassen, Plugin wechseln, Wiedergabe starten/stoppen, VDR beenden; dabei keine alten Handles/Fernbedienungsfoki oder unverwalteten Threads hinterlassen.

## Nachweisbare Integrations- und Paritätsmatrix vor jedem Addon

Für jede Funktion die folgende Matrix gegen den **tatsächlich funktionierenden** VDR-Suite-Webfrontend- und VDR-Pfad ausfüllen: Eingaben, Ergebnisanzahl, Sortierung, Metadaten/Titel, Pagination, Fehlerzustände, Grants, Live-Integration und Bedienpfad. Ein TV-Client darf nicht eine neue unabhängige Suche oder Aufnahmen-Sortierung erfinden.

| Teil | Erwartetes Ziel | Heute |
| --- | --- | --- |
| VDR-Menüstart | Menu öffnet, Back kehrt zum vorherigen Fokus zurück | Implementiert; vollständige TV-Abnahme offen |
| EPG / Timer / Aufnahmen | Native Aktionen und Suite-Design | EPG, Timeranlage, Timer-Menü, Aufnahmebrowser und Replay vorhanden; Detail-/Bearbeitungs-/Konfliktparität offen |
| Suchtimer | `epgsearch`-Plugin-Menü lokal; direkter Einstieg mit oder ohne `epgsearchonly` | Menüaufruf und Konfliktmenü implementiert; Bedienparität mit installiertem Plugin und reale Abnahme offen |
| Teletext | vorhandenes Plugin inkl. Farb-/Zurück-Tasten | Handoff implementiert; reale Abnahme offen |
| HbbTV | Start, Browser-Bild, Videos, Eingaben, Ende/TV-Rückkehr | Handoff implementiert; reale Abnahme offen |
| Bilder / Musik | image_next-Galerie, Diashow und mp3-Menü über Sidebar; zusätzliche Home-Rails gemäß HOME.MEDIA | Sidebar/Galerie implementiert; Home-Erweiterung beauftragt, reale Abnahme offen |
| Media Tools | Derzeit nicht Teil des lokalen Produktumfangs | Zurückgestellt; keine OSD-Abnahmepflicht |
| Videoplayer | Lokaler VDR-Replay, Pause/Seek, Audio/Untertitel, TV-Rückkehr | Nativer Player vorhanden; Geräteabnahme offen |

**Vergleich zu Konkurrenz:** Kodi und Plex dienen später als UX-Referenz für 10-Foot-Navigation, Suche und Medienbibliothek. Aktuelle Feature-Parität ist **nicht geprüft**. Kein fremdes Produkt rechtfertigt eine ungefragte Funktionsausweitung.

## Offene technische Prüfungen

1. Installierte VDR-API-Version, vorhandene OSD-Provider und Geräteausgabe.
2. Tatsächlich verwendbare VDR-Plugin-Aufrufe für Teletext/HbbTV und deren OSD-Ownership.
3. Lokale VDR-/Plugin-Schnittstellen für sämtliche VDR-eigenen Funktionen vorrangig nutzen; nur für Suite-eigene Funktionen die tatsächlich benötigten Public-v1-/SSE- oder nativen Plugin-Verträge prüfen. Kein pauschaler Public-API-v1-Client im Suite-OSD.
4. Native Bilder und Videos: OSD/Player-Funktionen des eingesetzten Ausgabeplugins und Rückkehr zum TV.
5. Reale Abnahme mit yaVDR und kompatiblem VDR-Plugin-Build; reine GitHub-Commits oder Quellcode-Tests sind kein Hardware-Nachweis.

## Gültige Suite-Quellen

Geprüfte Projektbasis: `hotzenplotz5/vdr-suite` `main@2142c8138008b020508f5acd43dba8cba1cb2985`, `AGENTS.md` Blob `55555d95e64159c62dd2b2a7d5c0f56834dc1529`.

- [Suite Addon-Paketierung](https://github.com/hotzenplotz5/vdr-suite/blob/2142c8138008b020508f5acd43dba8cba1cb2985/docs/development/addon-source-packaging.md)
- [Suite installierte Addon-Registry](https://github.com/hotzenplotz5/vdr-suite/blob/2142c8138008b020508f5acd43dba8cba1cb2985/docs/development/addon-installed-registry-contract.md)
- [Zurückgestellte HbbTV-Extraktion](https://github.com/hotzenplotz5/vdr-suite/blob/2142c8138008b020508f5acd43dba8cba1cb2985/docs/planning/hbbtv-addon-extraction-roadmap.md)

Das Suite-OSD ist **keine Reaktivierung** der zurückgestellten HbbTV-Addon-Extraktion.

## ZAP.3 – natives Home-Senderkarussell (0.9.49-dev)

Der bestehende cSuiteHome besitzt eine einzelne, kurz verzögerte Kanalabsicht (220 ms, letzte Auswahl gewinnt) im VDR-Eventloop. Nur horizontale Hero-Navigation bei bestehender Live-Skalierung löst sie aus; neue Eingaben, Kontextwechsel, externer Kanalwechsel und Destruktion verwerfen ausstehende Aktionen. Die native VDR-Gerätewahl und cChannels::SwitchTo bleiben Owner; das Menü bleibt bestehen (VDR 2.8.4 vdr.c: Channel display nur ohne Menu). ZapCache-Select bleibt optional und wird nach realem Umschalten freigegeben. ScaleVideo bleibt beim primären Ausgabegerät, der bestehende Ausschnitt wird nach dem Umschalten erneut gesetzt; das transparente Loch setzt die aktuelle native Kanalnummer voraus, nicht den älteren EPG-Snapshot. Kein eigener Decoder/Receiver, keine HTTP-Wiedergabe und keine Änderung der Core-Historie. Native SwitchTo kann selbst blockieren; die Dauer, das erste tatsächlich neue Bild und die physische TV-Ausgabe sind separat zu messen. EPG-Browsing und OK-Fallback bleiben erhalten.

### ZAP.4 – optional fresh-frame readback

The VDR main-thread-only `VaapiVideo-FrameState-v1.0` service takes a uint64_t pointer; zero means unavailable, upper bits are a display stream generation and the low bit means a fresh non-synthetic visible video commit was accepted. Only a different ready generation after the native switch permits the hero cutout. The placeholder stays opaque while pending; native idle dispatch is fast for at most two seconds, then ordinary idle. No worker, playback ownership, network request, new grant or additional fixed delay; providers without this service use the existing native channel readback. The gate does not assert A/V lock or continuous motion.
