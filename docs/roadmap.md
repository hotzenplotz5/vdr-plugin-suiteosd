# Suite-OSD – Roadmap

Stand: 2026-12-07 · Verbindliche Konsolidierung des Maintainers · Repository `hotzenplotz5/vdr-plugin-suiteosd`, `main`.

## Aktuelle Produktgrenze

SuiteOSD bleibt die native TV-Bedien- und Darstellungsoberfläche des lokalen VDR. Ziel ist funktionale und optische Parität zum Webfrontend im lokalen Produktumfang, keine technische Kopie und kein weiterer Remote-TV-Client. Die [AGENTS.md](../AGENTS.md#5-native-architektur-public-api-v1-und-geräte-pairing) und [Architektur](architecture.md) sind verbindlich.

- Native VDR-Owner: Kanäle, Live-TV, EPG, Timer, Aufnahmewiedergabe, Aufnahmebearbeitung, Schnitt und lokale Einstellungen. Suchtimer bleiben bei epgsearch. Vorhandene native VDR-/Plugin-Menüs und deren Aktionslogik verwenden und optisch integrieren; keine HTTP-Migration.
- Suite-Core-Owner: zentrale Suche, Metadaten, Cover/Fanart, Mitwirkende, Serienzuordnung, Empfehlungen und Historie. Media Tools bleiben bis zu neuer Freigabe im Webfrontend. Nur die hierfür erforderlichen bestehenden Public-v1-/SSE-Verträge integrieren; tatsächliche Vertragslücken beim jeweiligen Owner schließen. Ein entfernter Core-Daemon ist als Suite-Dienst zulässig, nicht als Remote-Wiedergabe-/Timer-Backend.
- HbbTV/Teletext bleiben bei vorhandenen Plugins, Musik bei mp3, Bilder bei image_next. Musik und Bilder ausschließlich in der Sidebar; bestehende Galerie und einklappbare linke Sidebar erhalten. Kein eigener Player, Remote-Streaming, Remote-Live-TV, Remote-Aufnahmewiedergabe, Remote-Timer-/Suchtimer-Verwaltung oder Fork des Ausgabeplugins.
- Bestehendes Geräte-Pairing, Rechtevergabe im Webfrontend, automatische Anmeldung und SSE vor Polling bleiben unverändert. Native Bedienung ist nicht von einer Core-Verbindung abhängig.

## Aktueller Nachweisstand

Produktcode: [SuiteOSD 4d7de19](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/4d7de19ceb725346fba19f8d795604629362a200), [CI #311](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47882896240): 14/14 erfolgreich, einschließlich VDR 2.8.3 und 2.8.4. Seriencover-Core: [2939263](https://github.com/hotzenplotz5/vdr-suite/commit/293926355b62a32f568255af1eac3a06e644df52), [API-Vertragstests #3515](https://github.com/hotzenplotz5/vdr-suite/actions/runs/47883257829) erfolgreich. [Core-Gesamt-CI #13954](https://github.com/hotzenplotz5/vdr-suite/actions/runs/47883257867) ist nicht vollständig erfolgreich (Build-Artefaktpfadprüfung); keine Core-Gesamtabnahme ableiten. Kein neuer Paket-/Installations- oder REAL-VDR/TV-Nachweis für diesen Produktcode. Detaillierte aktuelle Funktionsmatrix: [Webfrontend-Parität](webfrontend-parity.md).

## Verbindlicher Restplan

Die bestehenden Phasen-IDs bleiben erhalten; kein Neustart und keine neue API-Finalisierungsphase. Prioritäten beziehen sich auf die verbleibende Arbeit, nicht auf eine Wiederholung implementierter Features.

| Phase | Priorität | Stand und verbleibende Umsetzung | Beobachtbarer Abschluss |
| --- | --- | --- | --- |
| OSD.0–7 | Basis / Restabnahme | Native Home-/Skin-/Menü-/Plugin-Basis, Galerie und Paketweg vorhanden. Native Kanal-/EPG-Bedienung, Plugin-Handoff, Settings und Ausgabeprovider vollständig prüfen. | Native Bedienbarkeit und Rückkehr zum TV, kompatible ABI, keine unnötigen API-Abhängigkeiten. |
| OSD.8 | Hoch | Kanonische Aufnahmedetails vorhanden; fehlende Fakten, Galerie/Artwork, EPG-Detailverknüpfungen und konsistente Detail-/Replay-Ansicht vervollständigen. | Gleiche verfügbare Metadaten wie Web, native Aktionen, stabile Layouts und Fokus. |
| OSD.9 | Hoch | Cast-Navigation und Portraits im interaktiven Detail vorhanden; Bildvollständigkeit und weitere Detail-/Replay-Einstiege prüfen. | Mitwirkende vollständig, navigierbar und korrekt verknüpft; keine blockierenden Bildabrufe. |
| OSD.10 | Hoch | Personensuche vorhanden; Trefferumfang, Reihenfolge, Paging, Portraits und Ergebnisaktionen mit Web vergleichen. | Lokale Aufnahme exakt auflösen und abspielen, lokale EPG-Aktion ausführen, Fokus wiederherstellen. |
| OSD.11 | Hoch | Globale Suche mit Aufnahmen/EPG/Personen vorhanden; vollständige Ergebnis-/Detailparität; native Timeraktion aus EPG-Suchtreffern implementiert, Integrationstest und TV-Abnahme offen. | Gleiche fachliche Treffer, lesbare Detailansicht und erreichbare native Aktionen. |
| OSD.12 | Hoch | Serien-/Staffel-/Episodenstruktur und manuelle Seriencover implementiert; reale Cover-/Titelparität, Filmreihen, Metadaten-/Genre-/Serienzuordnung und Cover-Editor ergänzen, soweit für TV-Parität benötigt. | Kanonische Auswahl und sichtbarer Readback wie Web; bestehende Suite-Owner statt zweiter Metadatenlogik. |
| OSD.13 | Mittel | Lokale Wiedergabe und Löschdialog vorhanden; Gelb in lokal zugeordneten Aufnahmedetails öffnet die native, auf die Aufnahme positionierte VDR-Verwaltung mit vorhandenem Editor (Ordner/Name/Priorität/Lebensdauer/Altersfreigabe, Schnitt und Schnittmarken). Bedien-/Readback-Abnahme, Mehrfachaktionen und Gestaltungsdetails offen. | Tatsächliche native Aktion und Readback, keine Public-v1-Aufnahmebearbeitungs-Migration. |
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

Gelb in lokalen Aufnahmedetails (Home, Aufnahmenbrowser, Suche) übergibt die exakt zugeordnete native Aufnahme an VDRs `cMenuRecordings::SetRecording` und `cMenuMain(osRecordings,true)`. SuiteHome wird vor der Menüerstellung geschlossen. VDR öffnet die Ordnerhierarchie und positioniert die Auswahl; der Nutzer öffnet dort Info/Blau und im Info-Menü erneut Blau für den bestehenden Aufnahmeeditor. Kein automatisch eingespeister Editier-/Löschbefehl und keine eigene Datei-/Schnittlogik. Vor und nach der Übergabe wird der native Dateiname im VDR-Aufnahmebestand geprüft; fremde Public-v1-Treffer ohne lokale Zuordnung erhalten keinen Einstieg. VDR-eigene Menüaktionen, Rückkehr und Bestätigung bleiben erhalten. Auch laufende/bearbeitete Aufnahmen aus dem vorhandenen Löschdialog nutzen den gezielten Handoff. Referenz: upstream VDR 2.8.4 menu.h/menu.c (cMenuMain, cMenuRecordings, cMenuRecordingEdit), öffentlicher Einstieg ebenfalls in 2.8.3. Kein Core-/API-Wechsel. Implementierungsstand; Test und TV-Abnahme später, Mehrfachaktionen noch offen.

## OSD.8/9 – Mitwirkenden-Porträts in der Replay-Info (07.12.2026)

Die interaktive Aufnahmeinfo während nativer VDR-Wiedergabe übernimmt die nachgewiesene kanonische Aufnahmeidentität aus ihrem bestehenden Detail-Readback und lädt die Porträts der sichtbaren Cast-Karten über denselben authentifizierten Artwork-Transport wie Home/Aufnahmedetails. Ein asynchroner Worker pro Ansicht, maximal 24 Cache-Einträge, Fortsetzung beim horizontalen Scrollen, Abbruch beim Schließen und bestehende 401/403-Semantik; keine Netzwerkabfrage in der Zeichenfunktion selbst. Der Posterplatz bleibt beim Laden und bei fehlendem Poster stabil. Keine neue API, kein eigener Player, keine neuen Berechtigungen. Akzeptanz: Info während lokaler Wiedergabe, sichtbare Porträts, Scrollen über sechs Personen, Personensuche per OK und Rückkehr; fehlende Bilder dürfen die Bedienung nicht verhindern. Build, Funktions- und TV-Abnahme zurückgestellt. Weitere Detail-/Metadatenparität bleibt offen.

## OSD.8/12 – Erweiterte kanonische Detailfakten (07.12.2026)

Die gemeinsame Aufnahmeinfo (Home, Aufnahmenbrowser, Suche, Replay und native passive Aufnahmeinfo) zeigt zusätzliche Fakten aus dem bestehenden Public-v1-Detail: Filmreihenname, Originaltitel, Tagline, vollständige Daten, Produktionsländer, Netzwerke, Produktionsstatus, absolute Episodennummer, Bewertungsanzahl, bekannte Aufnahmedauer und Größe. Weitere Informationen stehen am Ende des vorhandenen scrollbareren Beschreibungstexts; kein neuer Menü-Owner und keine API-Änderung. Unbekannte Werte werden ausgelassen. Providerlaufzeit und gemessene Aufnahmedauer bleiben getrennt. Eingaben: vorhandene backendgebundene Detailprojektion; Ausgabe: Text mit identischer Scrollgrenze in den drei Darstellungs-Ownern. Keine neue Filmreihen-Gruppierung oder Zuordnungsmutation; diese bleiben OSD.12-Restarbeit. Modell- und HTTP-Fixtures ergänzt, Ausführung/Build/TV gemäß Maintainer-Auftrag zurückgestellt.

## OSD.10/11 – Vollständig scrollbarere Suchdetails (07.12.2026)

EPG-Suchdetails und kanonische Aufnahmetreffer ohne exakte native Zuordnung verwenden den vorhandenen Textumbruch mit sichtbarer Zeilenposition und Pfeiltasten zum Scrollen. Öffnen eines Treffers startet oben; Rückkehr behält die Suchauswahl. Der lesende Public-Aufnahmedetailpfad zeigt nun auch die erweiterten Metadatenfakten. Timerbestätigung/Abbruch und native Wiedergabezuordnung bleiben unverändert; keine Fernwiedergabe. Akzeptanz: lange EPG-Texte bis zum Ende, Public-Aufnahmedetails mit zusätzlichen Fakten, Rückkehr zur Trefferposition und unveränderte native Timeraktion. Navigationstest ergänzt, nicht ausgeführt; Build/Funktions-/TV-Abnahme zurückgestellt. Artwork in diesem Public-Detailpfad bleibt offen.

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

- Verbindliche Umfangskorrektur (Maintainer 07.12.2026): Musik- und Bilder-Rails entfallen aus der SuiteOSD-Home-Roadmap, nicht aus Webfrontend oder Addons. Musik als zusätzlicher Sidebar-Eintrag startet natives `mp3` (`hotzenplotz5/vdr-plugin-mp3`, `master`, `mp3.c::cPluginMp3::MainMenuAction`); Bilder behalten bestehenden `image_next`-Service-/Galeriepfad. Beide Glyph-Pfade, Sidebar-Geometrie und Navigation angepasst; keine neuen API-Zugriffe, Polls, Berechtigungen oder Player. Bestehende Navigation-/Artwork-Tests erweitert. CI und reale Plugin-Menüübergabe noch NOT_VERIFIED. Die zuvor als offen genannten Musik-/Bilder-Rails sind damit bewusst aus dem Scope genommen.

- API-v1-Detailprojektion: persistiertes `metadata.state` und optionales `settled` unterscheiden noch nicht abschließend ermittelte Daten von fehlenden/teilweisen Metadaten; Ladeplatzhalter und leere Cast-Liste entsprechend beschriften. Aktueller kanonischer Detailtitel vor älterem Compact-Card-Titel; Aufnahmedauer nur bei `durationKnown`, Erstsendungsdatum als Jahresfallback, Originaltitel/Tagline als sekundäre Zeile, deutsche Anzeige häufiger Cast-Rollen ohne Änderung der Identität. Cast-Fokus nach verkürztem Readback begrenzen; UTF-8-sichere Textkürzung. Keine neue Abfrage. HTTP-/Modelltests erweitert, CI NOT_VERIFIED. Seriencover-Vertragslücke präzisiert: Web `loadSeriesCoverSettings` nutzt `/api/backends/{backendId}/settings/series-artwork`, `publicGroupKey`/`seriesCoverGroupKeys` sind nur Zuordnungsaliase. Public-v1 Recording-Artwork-Vertrag enthält keine Gruppen-Cover-Referenz für diese manuelle Auswahl; noch beim Core-Owner zu ergänzen, keine private Browserroute in SuiteOSD.

- Detail-Performance: interaktiver Aufnahme-Detailowner übernimmt das kanonische Detail und Cast sofort nach dem autoritativen GET, statt auf beide seriellen Binärabrufe zu warten. Separater einzelner asynchroner Artwork-Readback nutzt dieselben exakten IDs und den gemeinsamen bisherigen Bildtransport, keine zweite Detailabfrage. Readbacks an native Datei, öffentliche Aufnahme-ID und Generation gebunden, Widerruf entfernt kanonische Daten wie bisher, Future beim Menüschluss an vorhandenen Reaper übergeben. Replay-/Skin-Leser nutzen weiter den gemeinsamen kombinierten Reader. Native Timing-Fixture hält Originalbildantwort zurück und verlangt tatsächlich ausgegebenen Titel vor Freigabe. CI und reale TV-Latenz noch NOT_VERIFIED.

- Detail-Layout: reservierter Posterplatz in der interaktiven Detailansicht hält Titel/Metadaten während Ladezustand, erfolgreichem Artwork-Readback und fehlendem Poster an gleicher Position. Test-OSD prüft zusätzlich die reale Titel-X-Koordinate; gehaltene Bildantwort darf den Titelflush nicht blockieren. Passive Skin/Replay behalten die vorhandene Darstellung. CI und echte TV-Abnahme noch NOT_VERIFIED.
