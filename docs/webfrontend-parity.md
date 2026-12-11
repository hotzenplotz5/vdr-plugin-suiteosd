# Webfrontend-Parität – SuiteOSD

Home v2: Web-Owner `home-recording-discovery.js` trennt 2:3-Artwork und `.media-home-discovery-copy`. SuiteOSD übernimmt diese Trennung, vergrößert die Karten und zeigt kompakten Fokuskontext statt permanenter Detailspalte. Native Aktionen bleiben unverändert. Kodi/Plex-Vergleich und reale TV-Abnahme nicht verifiziert.

Stand: 2026-12-07 · Produktcode [4d7de19](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/4d7de19ceb725346fba19f8d795604629362a200), Core [2939263](https://github.com/hotzenplotz5/vdr-suite/commit/293926355b62a32f568255af1eac3a06e644df52).

## Maßstab und Abgrenzung

Funktionale und optische Webfrontend-Parität **für den lokalen VDR**. Native VDR-/Plugin-Menüs und -Aktionen zählen als funktional integriert, wenn sie die Aufgabe per Fernbedienung erfüllen; keine zweite Fachlogik und keine Pflicht zur API-v1-Migration. Die Public API v1/SSE dient ausschließlich den vereinbarten Suite-eigenen Funktionen. Der Core-Daemon darf entfernt laufen, die lokale VDR-Wiedergabe und native Aktions-Ownership bleiben unverändert. Verbindlich: [AGENTS.md](../AGENTS.md), [Architektur](architecture.md), [Restplan](roadmap.md).

## TV-Gestaltungsabnahme 09.12.2026

Neue Freigabe: gleicher Kachelrahmen und gleiche Geometrie, ruhiges dunkles
Webfrontend-Farbschema, getrenntes EPG-Artwork/Metadaten und sichtbare
Fernbedienungshinweise statt Mini-Buttons. OK auf Jetzt startet lokales TV,
OK auf Als Nächstes öffnet Details, Rot/Record öffnet den nativen Timerdialog,
Info öffnet Details. Keine HTTP-Migration; TV- und CI-Nachweis separat.
Gemeinsame gedeckte Auswahlpalette auch für native Menüs, Aufnahmen,
EPG, Einstellungen, Suche, Skin-Overlays und Galerie. Raster, Karussell,
Spiegelung und Navigation bleiben unverändert. Home-Fernbedienung:
`NATIVE_HOME_REMOTE PASS` in [CI #357](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/48290318262).

## Aktuelle Funktionsmatrix

Quellcode-Stand, keine pauschale Hardwareabnahme. Web-Owner-Dateien der ursprünglichen Matrix bleiben im historischen Teil nachlesbar.

| Bereich | Aktueller Owner / Implementierungsstand | Noch zur Parität / Abnahme |
| --- | --- | --- |
| Home | Native Live-/EPG-Karten; Public-v1-Historie, neue Aufnahmen, Film-, Genre-, Ordner- und Serienreihen; asynchrone Poster und SSE | Inline-Random-Folder implementiert; alle verfügbaren Cover, Reihenfolge/Counts/Paging, reale Ladezeiten, Fokus-/Scrollstabilität |
| Kanäle / Live-TV | Lokaler VDR, Live-Karussell und native Vorschau | Kanalansicht, Filter/Programm/Aktionen und reale Provider-Geometrie |
| EPG | Native VDR-Timeline, Logos, Detail, Timeranlage | Detail-/Metadaten-/Personenparität, native Timeraktion aus EPG-Suchtreffern implementiert; weitere Aktionen und aktualisierte Anzeige prüfen |
| Timer | Lokaler VDR: `kTimers`, Anlage aus Home/EPG/Suchdetail, Duplikaterkennung, gestaltete Timerliste, native Aktivierung/Editor mit LSTT-Readback im isolierten VDR; epgsearch-Konfliktstatus und direkter Konfliktmenü-Aufruf | Reale Konfliktprüfung, Verzeichnisse, Löschen, Editor-Speicherung und TV-Abnahme prüfen; vorhandene VDR-Menüs nutzen |
| Suchtimer | Native `epgsearchonly`-Menüübergabe bzw. direkte epgsearch-Service-Liste, allgemeines Menü als Fallback; Gelb öffnet natives Konfliktmenü | Editor, Vorschau, Filter, Verzeichnisse, Aktivierung/Löschung, Rückkehr und echte Readbacks mit installiertem epgsearch prüfen |
| Aufnahmenbrowser | Native VDR-Liste/Ordner, Public-v1-Genre-/Card-Projektion, lokale Wiedergabe und Löschdialog | Sortierung, Filter, Counts, Titel, Paging, Ordnerbilder und Fokus; Mehrfachaktionen nicht Teil des SuiteOSD-Umfangs |
| Aufnahmedetails | Gemeinsamer kanonischer Hero, erweiterte Fakten, Poster/Fanart, Cast-Porträts auch in Replay und lesender Public-Suche | Bildergalerie in lokalen, lesenden Public-Details und Replay hinzugefügt; Bildvollständigkeit, reale Ladezeit und Geräteabnahme offen |
| Personen / Suche | Public-v1-Aufnahme-/EPG-Suche, Personenprojektion, Bildschirmtastatur, Paging, scrollbare Suchdetails und kanonischer Aufnahme-Hero | Trefferbilder/Personenbildparität und lokale Wiedergabezuordnung prüfen; native EPG-Timeraktion implementiert, Abnahme offen |
| Serien / Filmreihen | Public-v1-Serien-/Staffelgruppen mit manueller Hierarchie und Seriencover-Vertrag; Filmreihenname, manueller Genre- und Film-/Serien-/Episoden-Metadateneditor | Filmreihengruppen auf vorhandenen Film-/Genre-Seiten und kanonische Mitgliederansicht implementiert; reale Cover-/Filmreihen-Abdeckung und Metadateneditor-Abnahme offen; Cover-Editor/Kandidatenbildauswahl bleiben ausschließlich im Web |
| Aufnahmebearbeitung | Lokaler VDR, Löschdialog, native Replay-Keys; Gelb in lokalen Aufnahmedetails öffnet die native VDR-Verwaltung mit positionierter Aufnahme und vorhandenem Editor | Native Bearbeitung/Ordnerwahl/Schnittmarken/Schnitt und Readback am Gerät prüfen; keine Mehrfachaktionen und keine Public-v1-Migration |
| Wiedergabe / Historie | Lokaler VDR-Replay, Public-v1-Continue/Recent lesend, explizite lokale Resume-Übernahme | Native Frameposition im Suite-Replay und strikter Core-Progress-Revisionsread ergänzt; autorisierter nativer Schreibvertrag/Activity-Readback und reale Replay-Bedienung noch offen |
| Media Tools | Zurückgestellt; keine OSD-Bedienung | Kein Bestandteil der aktuellen Paritätsabnahme; Core/Web unverändert |
| Bilder / Musik | image_next-Galerie und mp3-Handoff über Sidebar | Reale Galerie-/Diashow-/Menüabnahme; zusätzliche Musik-/Bilder-Home-Rails seit 10.12.2026 beauftragt (HOME.MEDIA) |
| HbbTV / Teletext | Vorhandene native Plugin-Handoffs | Farbtasten, Fokus, Video, Rückkehr und Stabilität am Gerät |
| Einstellungen / Pairing | Native VDR-/Plugin-Einstellungen, Geräte-Pairing, Core-Verwaltung teilweise | Benötigte Suite-Settings, gültige Credentials nach Neustart/Reconnect, keine Human-Loginmaske; Rechtevergabe bleibt im Web |
| Gestaltung / Performance | Native TrueColor-Skin und Home, begrenzte Caches, asynchrone Readbacks | Konsistenter Stil, lesbare TV-Texte, reale D-Pad-/Lade-/Flush-Messungen und Hardwareabnahme |

## Nicht zum Paritätsumfang gehörend

Keine Cover-Auswahl oder Kandidatenbildbearbeitung im SuiteOSD (Maintainer 08.12.2026); vorhandene kanonische Cover und lesende Galerie bleiben, No-Artwork-Fallback ohne zusätzliche Abfrage. Keine Integration der Public-v1-Timer-/Suchtimer- oder Aufnahmebearbeitungs-API als Ersatz für native lokale VDR-Aktionen. Kein Remote-Live-TV, keine Remote-Aufnahmewiedergabe, keine Remote-Timerverwaltung, kein eigener Player/Streaming-Client. Keine Vollständigkeitsquote über alle Public-v1-Routen als Projektziel. Vorhandene native VDR-SVDRP-Peer-Funktionen bleiben erhalten. Zentrale Suche und Metadaten werden weiterhin über den bestehenden autorisierten Core-Kontext bezogen; fremde IDs dürfen keine ungeprüften lokalen Aktionen auslösen.

## Nachweis und Abnahme

[SuiteOSD CI #311](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47882896240): 14/14 erfolgreich; [Core-API-Vertragstests #3515](https://github.com/hotzenplotz5/vdr-suite/actions/runs/47883257829) erfolgreich. Vollständige Core-CI noch rot ([#13954](https://github.com/hotzenplotz5/vdr-suite/actions/runs/47883257867)); keine neue Paket- oder TV-Abnahme nachgewiesen. Jeder offene Bereich benötigt seinen tatsächlichen Owner-/Aktions-/Readback-Nachweis gemäß AGENTS.md. Lokale Timer- und Aufnahmemutationen am realen VDR nur ausdrücklich autorisiert testen.

## Native Timeraktion aus der Suche (OSD.10/11/14)

Web-Referenz: EPG-Treffer öffnen und Aufnahme programmieren; native SuiteOSD-Aktion verwendet den bestehenden lokalen VDR-Timerowner. Eingaben: exakte Sender-ID, Event-ID, Start-/Endzeit aus dem bestehenden Public-v1-Suchreadback; kein neuer Timer-HTTP-Aufruf. Ergebnis: VDR-Timer mit tatsächlichem Readback, sichtbare Erfolg-/Duplikat-/Fehlermeldung. Abbruch ohne Mutation, Rückkehr mit unveränderter Auswahl/Paging; keine Änderung von Grants oder Timer-Owner. [Produktcode cd672bd](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/cd672bd23975e5190045e83ffe78f4a5a83489ed), [Fixture 2215d95](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/commit/2215d9551b4cc93aaefd3187fed4da5e35301331), [CI #314](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/47891969960). Headless-Test erfolgreich in #313; native Fixture und vollständige TV-Abnahme noch nicht nachgewiesen. Kodi/Plex-Vergleich für Timeraktion nicht erneut verifiziert.

## Historische Paritätsnachweise

Die frühere Matrix und die datierten Fortschrittsberichte bleiben als Nachweise unverändert erhalten. Historische Human-Login-, Socket-, Artwork- oder fehlende Home-Beschreibungen sind durch die oben genannte Zielarchitektur und aktuelle Matrix überholt.

### Ursprünglicher Stand nach dem ersten TV-Test

Quellenbasis: [VDR-Suite main 52c67da](https://github.com/hotzenplotz5/vdr-suite/tree/52c67da2c74a2757785ded3eb3bccecc703756ce) und [SuiteOSD 0.9.5-dev, 8bcb0a1](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/tree/8bcb0a1406d02c5169543d4808a29e2718d52354). Hardwareevidenz: Nutzerfotos vom 25.11.2026 (Home, Live-Kanalinfo, EPG, Aufnahmen, Genre, Live-Vorschau, Replay, native Aufnahmeinfo). Quellenmatrix, keine vollständige Laufzeit- oder Einzelbutton-Abnahme.

| Bereich | Web-Owner (Datei unter web/frontend) | SuiteOSD-Basis | Fehlende bzw. zu prüfende Parität |
| --- | --- | --- | --- |
| Home | home-live-hero.js, home-now-next.js, home-recording-discovery.js, home-continue-watching.js | Snapshot, Jetzt/Nächste, Aufnahmen | Weiterschauen, zuletzt gesehen, Genre-/Ordner-/Serienreihen, tatsächliche Home-Video-Vorschau, Kontextaktionen |
| Kanäle | modules/channels.js | native Kanalinfo, EPG-Gruppen, Live-TV | eigene Kanalansicht, Filter/Paging, Senderprogramm und Aktionen |
| EPG | app.js, epg-detail-owner.js, epg-metadata-detail.js | fünf Ansichten, Logos, Detail, Timererstellung | Detail-Parität, Metadaten/Personen-Verknüpfungen, Suche, Live-Aktualisierung, Timer-/Suchtimer-Aktionen |
| Aufnahmenbrowser | recordings2.js, recordings2-browser-view.js, recordings2-browser-cards.js | Ordner/Genre/Alle, Sortierung, Löschdialog, PIP | Web-Sortierung/Filter/Paging, Titelprojektion, konsistente Zähler, Ordnerbilder und Einzelauswahl prüfen |
| Aufnahmedetail | recordings2-hero-detail.js, recordings2-metadata-detail.js, recordings2-metadata-view.js | Home/Browser-Detail, native VDR-Detailseite, Replay-Info | einheitliche Detailnavigation, alle Fakten, Bildergalerie, Zuordnung, Personen/Verknüpfungen, Scrollgrenzen |
| Personen | recordings2-person-search-view.js | TVScraper-Service liefert lokale Namen/Rollen/Portraitpfade | klickbare Cast-Karten, gleiche Aufnahme-Treffer und Detail-/Play-Aktionen; Biografie nur bei belegter Quelle |
| Globale Suche | modules/global-search.js | kein durchgängiger eigener Sucheinstieg; epgsearch-Handoff ist etwas anderes | Bildschirmtastatur, Titel/Personen, Treffergruppen Aufnahmen/EPG/Personen, Bilder, Treffergründe, Back/Fokus |
| Serien/Filmreihen | home-recording-discovery.js, recordings2-metadata-assignment.js | Metadaten mit Staffel/Episode | Hierarchie, Staffel-/Episodenlisten, Cover, Zuordnung/Editor, Sammlungen |
| Bearbeitung | recordings2-actions.js, recordings2-move-editor.js, recordings2-marks-editor.js | native VDR-Menüs und Browser-Löschdialog; VDR-Replay-Keys | Umbenennen/Verschieben, Ordnerwahl, Schnittmarken/Cut, Ergebnisprüfung, identische native Aktionen |
| Timer | modules/timers.js | native kTimers und EPG-Erstellung | Konfliktanzeige, Formulare, Verzeichnisse, Edit/Delete/Readback im Suite-Design prüfen |
| Suchtimer | modules/searchtimers.js | epgsearch/epgsearchonly-Handoff | echtes Suchtimer-Menü, Preview, Filter/Verzeichnis/Workflow/Readback; keine zweite Suchregel-Engine |
| Media Tools | modules/media-import.js | erste Core-Settings, kein vollständiger Medienjob-UI | Import/Prüfen/Metadaten, Batch, Fortschritt, Ergebnis, bestehendes SSE |
| Bilder | image_next-Vertrag im SuiteOSD, docs/image-next-integration.md | Galerie/Raster/Karussell-Code | echtes installiertes image_next, Quellen, Vollbild/Diashow, Bedienabnahme |
| Einstellungen | settings-*-Dateien | native VDR-/Plugin-Setup, erste Core-Admin-Aktionen | vollständiger Vergleich Konten, Geräte, Addons, Transcode/Medien, Pairing/Rechte mit bestehenden Ownern |
| HbbTV/Teletext/Replay | live-tv-view.js, teletext-view.js, recordings2-playback.js | bestehende Plugins und nativer Player | Handoff, Tonspuren, Untertitel, Seek/Marks, Rückkehr; Hardware-Abnahme |
| Gestaltung | bestehendes Webdesign und docs/approved-tv-home-design.md | TrueColor, Logos, Fanart | echte Icons, Kontrast, Artwork, Textumbrüche, Fokus und einheitliche Details |

## Personen und Suche – nachgewiesener Vertrag

- TVScraper `cScraperVideo::getCharacters(true)` liefert `getPersonName()`, `getCharacterName()`, Typ und lokalen Bildpfad. Keine belegte stabile Personen-ID/Biografie im nativen Service. Werte unter gültigem VDR-Objekt kopieren; Bilddekodierung erst danach.
- Web `recordings2-person-search-view.js::findRecordings` nutzt `fetchClientRecordingPersons` mit gewähltem Backend, Name, limit 20, same-origin, no-store. `api/client-api.js` sendet an `/api/vdr/recordings/persons/search`. Ergebnisse aus `matches[].recording`; Klick öffnet vorhandene Detail-/Wiedergabefunktionen. Fehler und leer sind getrennt.
- Web `modules/global-search.js` nutzt `fetchClientGlobalSearch` an `/api/search`, Backend, query, limit 24, offset 0; Resultatgruppen Aufnahmen, EPG und Personen inkl. Treffergrund und Portrait. Alte Suchanfragen werden abgebrochen/ignoriert. Das ist nicht ein Suchtimer.
- Vorhandene Owner: `GlobalSearchController`, `RecordingPersonSearchController`, `PersonController`, persistente Suchprojektionen. Kein zusätzlicher Index im VDR-Prozess, kein TVScraper-Vollscan bei jedem Klick.
- OSD-Session und erlaubter Backend-Kontext müssen mit den bestehenden Ownern zusammenpassen. Keine neue Authentisierung, kein pauschaler Root-/Device-Bypass, keine neuen Grants. Normale native VDR-Aktionen bleiben unabhängig. Native Such-/Detailprojektionen müssen dieselben Treffer, Titel, Reihenfolge und Paging-Semantik wie der vorhandene Dienst erhalten.
- Der `cSkinDisplayMenu` ist ein passiver Renderer. Native Standardmenü-Tasten dürfen nicht durch einen erfundenen Skin-Key-Handler umgeleitet werden; klickbare Personen gehören in ein echtes VDR-Menü/OSD-Objekt.

## Replay-Info: Cast-Artwork (07.12.2026)

Die interaktive native Replay-Info lädt die sichtbaren kanonischen Porträts asynchron über denselben vorhandenen Artwork-Owner wie die Aufnahmeinfo (Web-Vorlage: `recordings2-hero-detail.js`, Cast-Leiste). Namen, Rollen, Auswahl und Personensuche bleiben unverändert. Erwartete Abnahme: erste sechs und nach Scrollen weitere Porträts, fehlende Bilder, 401/403, Schließen während Abruf und native Replay-Rückkehr. Implementiert; BUILD, PRODUCTION-INTEGRATION und REAL-VDR/TV NOT_VERIFIED. Kodi/Plex-Vergleich nicht erneut verifiziert.

## Erweiterte Detailfakten (07.12.2026)

Referenz: Public-v1 Recording-Metadatenvertrag (`api/public-recording-metadata-detail.md`), Web `recordings2-hero-detail.js` (Dauer, Größe, Bewertung, Veröffentlichung) und `platform/helpers.js` (kanonische Metadatenprojektion). Gemeinsames OSD-Textmodell zeigt zusätzliche bekannte Fakten einschließlich Filmreihennamen; keine neue Zuordnungslogik. Lesende Akzeptanz: bekannte/fehlende Werte, gemessene Dauer getrennt von Providerlaufzeit, vollständige Scrollbarkeit im interaktiven Detail, Replay und passiven VDR-Renderer. IDs, Grants, Sortierung und Aktionen unverändert. Modell-/HTTP-Fixtures ergänzt, nicht ausgeführt; BUILD, PRODUCTION-INTEGRATION und REAL-VDR/TV NOT_VERIFIED. Filmreihenbrowser und Editoren bleiben offen. Kodi/Plex-Vergleich nicht erneut verifiziert.

## Suchdetail-Textnavigation (07.12.2026)

EPG- und Public-Aufnahmedetails ohne lokale VDR-Zuordnung bleiben lesend erreichbar und sind vollständig scrollbar; Zeilenposition sichtbar, Start am Anfang, Trefferfokus beim Zurück erhalten. Public-Aufnahmen verwenden die erweiterten kanonischen Detailfakten; zusätzliche Artwork-/Cast-Parität bleibt offen. Native Timerbestätigung bleibt unverändert. Navigationstest ergänzt; Ausführung, BUILD, PRODUCTION-INTEGRATION und REAL-VDR/TV NOT_VERIFIED.

## Kanonischer Hero in der Aufnahmesuche (07.12.2026)

Auch lesende Public-Aufnahmesuchdetails verwenden den vorhandenen gemeinsamen Hero mit asynchronem Poster/Fanart und navigierbaren Mitwirkenden. Identität, Backend und Geräteprofil stammen aus dem bestehenden Suchdetail-Readback; keine Wiedergabeaktion für nicht lokal zugeordnete Treffer. Personensuche stellt den Detail-/Cast-Fokus wieder her. Akzeptanz: kanonische Fakten, Bilder, Scrollen, Personensuche, Fokus, Fehl-/Denied-Fälle. Kein neuer API-Vertrag, keine neue Fachlogik. Navigationstest ergänzt, nicht ausgeführt; BUILD, PRODUCTION-INTEGRATION, REAL-VDR/TV NOT_VERIFIED.

## Manueller Genre-Editor (07.12.2026)

Web-Owner `recordings2-metadata-genre.js`, Public-v1-Vertrag `api/recording-browse-epg.md`, `ManualRecordingMetadataApiRuntime` und `MetadataController::getManualRecordingGenre/setManualRecordingGenre`. Native Aufnahmedetails öffnen per 0 eine asynchrone kanonische Genre-Auswahl, OK speichert/entfernt die manuelle Zuordnung; keine Änderung nativer Aufnahme-/Automatik-Genres. Liste/Label/ausgewählte ID vom Core, Backend-/rec-ID-Readback, Geräte-Grant/Fehler unverändert; Rückkehr zur vorherigen Detailansicht. HTTP-Fixture für GET, POST, Clear und 403 ergänzt. Ausführung, BUILD, PRODUCTION-INTEGRATION, REAL-VDR/TV NOT_VERIFIED. Kodi/Plex-Vergleich nicht erneut verifiziert.

## Manueller Metadateneditor (07.12.2026)

Web-Owner `recordings2-metadata-assignment.js`, Public-v1-Routen `manual/search/seasons/episodes/assign/withdraw` im bestehenden ManualRecordingMetadataApiRuntime und MetadataController. Aufnahmedetails öffnen per 1 Titel-/Medientypauswahl, kanonische Treffer, Staffeln, Folgen und explizite Bestätigung. Liste, Provideridentität, Revision und Speicherung bleiben beim Core; GET-Readback nach Mutation, Fehler ohne automatische Wiederholung, Back stellt die vorherige Auswahl wieder her. Titel/Datum/Beschreibung vorhanden, Kandidatenposter offen. HTTP-Fixture für Serienpfad und Revision ergänzt; UNIT/CONTRACT-Ausführung, BUILD, PRODUCTION-INTEGRATION, REAL-VDR/TV NOT_VERIFIED. Kodi/Plex-Vergleich nicht erneut verifiziert.

## Serienhierarchie-Editor (07.12.2026)

Web-Owner home-recording-discovery.js, RecordingSeriesHierarchyApiRuntime, Public-v1 Serien-Genre-Collection. Staffel, benannte Specials/eigene Gruppen, Sortierung und Folgenbereich; unveränderte rec-ID und Core-Revision; Wiederherstellung der automatischen Zuordnung. Rücklesbare Wirkung über vorhandenen Member-Readback. HTTP-Fixture ergänzt; Ausführung, BUILD, PRODUCTION-INTEGRATION und REAL-VDR/TV NOT_VERIFIED.

## Filmreihengruppierung (08.12.2026)

Web-Basis: collectionName im vorhandenen Metadaten-Detail und seitenweise native/manuelle Kartenprojektion. Core erweitert dieselbe Cache-Abfrage um eine opake Filmreihen-ID und die vorhandene Recording-Collection um einen zielgerichteten Member-Read. OSD gruppiert nur die jeweilige Film-/Nicht-Serien-Genre-Entdeckungsseite; Counts/Paging bleiben Recording-basiert, derselbe Gruppenlink kann auf mehreren Elternseiten vorkommen. Eine fehlende oder unbrauchbare optionale ID lässt den Einzelfilm sichtbar. Gruppenansicht enthält alle aktuell zugeordneten Aufnahmen unabhängig vom Elternfilter; bestehende Aufnahmetitel/Poster, Core-Reihenfolge, rec-ID, Grants und native Wiedergabe bleiben maßgeblich. Akzeptanz: gleiche Collection-ID, unterschiedliche gleichnamige Gruppen, mehrere Elternseiten, ältere Core-Antwort, Gruppenöffnung, Member-Paging und Back, SSE-Readback. Keine neue lokale Metadatenlogik. HTTP-/Modelltests ergänzt, Ausführung und reale TV-/Kodi-/Plex-Parität noch nicht verifiziert.

## Aufnahmebilder (07.12.2026)

Web-Owner recordings2-metadata-view.js, vorhandenes Public-v1 preferredArtwork/images und binärer Artwork-Owner. Taste 3 öffnet die Bildansicht mit bevorzugtem Bild zuerst, kanonischen IDs, asynchroner bildweiser Navigation und Rückkehr zum vorherigen Detail. Keine erfundenen Quellen; HTTP-Fixture ergänzt, Ausführung/BUILD/PRODUCTION-INTEGRATION/REAL-VDR/TV NOT_VERIFIED. Replay-Bilderansicht bleibt offen.

## Automatische Serienergänzung (07.12.2026)

Web-Referenz: Core 6154180/604d51a, home-recording-discovery.js, readFreshRecordingMetadata. Kompakte Gruppen sofort anzeigen; pro unvollständiger Gruppe ein nachgelagerter GET-Readback einer repräsentativen Folge mit bestehender Geräte-Autorisierung. Poster-ID und Serientitel aus derselben Detailantwort, kein eigener TMDb-Resolver, keine native Pfad-Heuristik. Manuelle Seriencover behalten Priorität. Auswahl/Scrollen und offene Serienansichten bleiben über opaque Gruppenschlüssel verknüpft. HTTP-Fixture ergänzt; Ausführung/BUILD/PRODUCTION-INTEGRATION/REAL-VDR/TV NOT_VERIFIED.

## Personensuche: Aufnahmen und EPG

Ausgewählte Person bleibt als Suchbegriff erhalten; beide getrennt autorisierten Public-v1-Ergebnisbereiche und ihre jeweiligen Gesamtzahlen sind im selben Ergebnisbild erreichbar. Grün bzw. Links/Rechts wechseln Bereich, auch ohne Treffer; die erste Seite wird bei vollständigem Readback ohne neuen HTTP-Auftrag verwendet. Grün aus Details wechselt bei inaktivem Cast/Timerdialog. EPG-Zeit/Sender/Titel/Person, native Timeraktion unverändert. Teilfehler bleiben sichtbar und werden nicht als 0 Treffer dargestellt. Generic-Search-Owner unverändert, kein neuer Grant oder zweiter Matcher. Navigation/HTTP-Fixture ergänzt; echte TV-Abnahme offen.

## Bilder der Suchergebnisse

Web-Owner global-search.js; Public-v1 search card preferredArtworkId, personPortrait, artworkAvailable und bestehende GET Recording-/EPG-Artwork. Feste native Bildspalte, nur sichtbare Treffer, ein asynchroner fokussierter Bildauftrag; fehlende Bilder ändern keine Trefferzahl oder Navigation. EPG-only-Porträts ohne autorisierte Recording-Referenz und tatsächliche Bildvollständigkeit bleiben offen. HTTP-Fixture ergänzt; echte TV-Abnahme offen. Kodi/Plex-Vergleich nicht erneut verifiziert.

## EPG-Detailanreicherung

Bestehender TVScraper-GetScraperVideo/NativeHomeCache für lokale Home-/Timeline-Details und exakt korrelierte Suchereignisse (Backend, Kanal-ID, Event-ID, Start/Ende); bevorzugtes Public-v1 EPG-Artwork mit bestehender direkter Route als 404-Fallback im Suchdetail. Scrolltext, Mitwirkende per Blau/OK in bestehende Personensuche; native Timeranlage bleibt unverändert. Kein Rich-Cast im geprüften öffentlichen EPG-Detailvertrag, kein neuer Grant oder Provider. Modell-/HTTP-Fixture ergänzt; vollständige Remote-Metadaten- und echte TV-Abnahme offen.

## Native Timer-/Suchtimerabnahme

VDR 2.8.4: vorhandene native cMenuTimers::Delete (Gelb) und Interface::Confirm (OK/Back). Isolierte Runtime-Fixture erweitert um Abbruch, bestätigte Löschung, LSTT-Readback. epgsearch Upstream 0118b412: cMenuEPGSearchExt, cMenuSearchActions, cMenuSearchResultsForSearch, cMenuSearchEdit Directory/Select und cMenuConflictCheck über vorhandene native Owner. Keine HTTP-Timerverwaltung. Reale epgsearch-Installation und vollständige TV-Bedienung NOT_VERIFIED; bisherige Fixture prüft native Menüübergabe, nicht echte Suchlogik.

## Akzeptanzmatrix OSD.8–11

| Aspekt | Referenz / Prüfung |
| --- | --- |
| Eingaben | gleiche Personennamen (auch Umlaute), Titel, Backend; gleiche native Aufnahme/Event-Identität |
| Ergebnisse | keine Doppeleinträge durch Rollen-/Sprachaliase; gleiche Trefferanzahl/Sortierung des Index; stabile Identität beim Öffnen |
| Metadaten | Titel, Episodenname, Rollen, Genre, Bildfallback; keine erfundenen Biografien |
| Paging | Cast ohne Abschneiden der Gesamtliste; Suchlimit/Offset des bestehenden Dienstes; später weitere Seiten erreichbar |
| Fehler | keine Ergebnisse vs. Dienstfehler getrennt; fehlende Portraits nur Textfallback |
| Berechtigungen | bestehende Sitzung/Backend-Sicht; keine zusätzlichen Regeln und kein Zugriff über fremde Backend-IDs |
| Live-Integration | Nutzer wählt Person -> Suche im vorhandenen Index -> Aufnahme/EPG-Detail -> Wiedergabe/Timer über bisherigen Owner; Zurück stellt Detail/Fokus wieder her |
| Regression | Headless-Modelle + echter Servicevergleich Web/OSD mit I, Robot / Will Smith und einer Serie; Live-TV-Vorschau/Replay-Rückkehr am Gerät |

Kodi/Plex sind UX-Referenzen für interaktive Medienbibliotheken. Ein aktueller, quellengestützter Wettbewerbsvergleich und vollständiger Web/OSD-Button-Test sind noch offen; keine behauptete Gesamtparität.

OSD.10/11 Transportbasis: Der vorhandene Core-HTTP-Client bietet jetzt die read-only Methoden `recordingPersons` und `globalSearch` mit explizitem Backend, Query-Encoding, Counts, Paging und bestehenden Sitzungsheadern. HTTP-Mock prüft beide realen Web-Routen sowie UTF-8/Sonderzeichen und Metadatenprojektion. Noch nicht aus der Cast-/Suchoberfläche aufgerufen. Vor UI-Wiring: tatsächlich lokales Backend und bestehende Lese-Session auf yaVDR bestimmen; stabile Zuordnung der Ergebnisse zu nativen Aufnahme-/EPG-Aktionen nachweisen. Kein Hardcoding eines fremden Backend-Kontexts und kein zweiter Index.


## Reale Core-Leseprobe (26.11.2026)

Auf yaVDR wurden beide Web-GETs ohne Sitzung mit `authentication_required` beantwortet. Mit der bestehenden Human-Browsersitzung funktionieren beide Routen für `backend=default`, `Will Smith`, `limit=3`: Personensuche 10 Aufnahmen insgesamt, 3 geliefert (Rollen und native Identitäten); globale Suche 9 Aufnahmen, 1 EPG-Treffer, 3 Aufnahmen auf der Seite, Personenbildreferenz und `recordingHasMore=true`. Die unterschiedlichen Counts und Reihenfolgen werden beibehalten; ihre Ursache wurde nicht untersucht. Ein reduzierter HTTP-Regressionstest bildet diese Antwortformen mit synthetischen Dateipfaden ab. Das bestätigt den lesenden Vertrag, nicht die TV-Bedienung oder die aktuelle Existenz jedes Aufnahme-/Event-Objekts. Native Wiedergabe muss die konkrete Identität im lokalen VDR auflösen; keine Titelheuristik. Die bestehende Sitzung muss für Suche und Rückkehr sinnvoll wiederverwendet werden, ohne pro Klick eine Anmeldung zu erzwingen. Kein neuer Auth-Bypass, keine weitere Berechtigungsregel.


## Interaktive Suche im Suite-Menü (26.11.2026)

Die Suite-eigenen Home-/Aufnahmebrowser-Details öffnen über die Mitwirkenden-Auswahl per OK die vorhandene Personensuche. Eigener Sidebar-Eintrag Suche mit Bildschirmtastatur (inkl. Umlauten), Treffergruppen, Paging, native Aufnahme-Identität und Wiedergabe; EPG-Treffer öffnen zunächst eine Lese-Detailseite. Suche nutzt eine Human-Browsersitzung im Menü-Lebenszyklus; Login erst bei HTTP 401, Wiederverwendung für weitere Suchen, kein Passwortspeicher. Der native VDR-Kontext ist das vorhandene lokale `default`-Backend; fremde oder nicht mehr vorhandene Treffer werden nicht anhand des Titels als lokale Aufnahme geöffnet. Der passive Standard-VDR-Aufnahmeinfo-Skin und Replay-Info sind noch nicht vollständig mit der Suchnavigation verbunden. Echte Geräteabnahme, EPG-Timeraktion aus Suchtreffern, Trefferbilder, vollständige Detailgestaltung und Portierung weiterer Webfunktionen bleiben offen.


0.9.6-dev: Der gemeinsame Aufnahme-Hero verwendet die konkrete Webfrontend-Vorlage `recordings2-hero-detail.js` (dunkler Hintergrund, großflächige Fanart, Poster, Fakten, Inhalt, Mitwirkenden-Leiste). Die interaktive Suite-Aufnahmeinfo navigiert direkt auf der sichtbaren Cast-Leiste; die native Standard-VDR-Info nutzt denselben Renderer, bleibt jedoch unter VDR-Tasten-Ownership und verweist auf den Suite-Aufnahmenbrowser. Die Suite-Replay-Info übergibt eine ausgewählte Person per bestehendem VDR-Plugin-Handoff an die Suchansicht; Rückkehr/Fokus im Replay noch hardwareseitig zu prüfen. Keine neue VDR-Core-Abhängigkeit und kein Ausgabeplugin-Fork.


## Home 0.9.7 – Core-Datenreihen

Aus `home-continue-watching.js`, `home-recently-watched.js`, `home-recording-discovery.js` und `genre-client-api.js` übernommen: bestehende Human-Sitzung, POST `operation:list` für Weiterschauen/Zuletzt angesehen, GET Genre-/Ordner-/Aufnahmenquery mit kanonischen IDs, Release-Jahrfilter `currentYear-4..currentYear`, serverseitige Reihenfolge und Trefferzahlen, kein zusätzlicher Suchindex. Erste Home-Seite je Reihe beim Fokussieren (kein Polling); fehlende Sitzung meldet der Server, OK führt zur vorhandenen Login-Tastatur. Native lokale Neuaufnahme-Reihe bleibt auch ohne Core erreichbar. Ordner-/Genre-Auswahl öffnet eine eigene paginierte Sammlung; exakte native Aufnahme-ID führt zur lokalen Detailansicht und Wiedergabe. Fortsetzen setzt auf ausdrückliche Auswahl den nativen VDR-Resume-Eintrag, Von vorn löscht ihn wie der VDR. Cross-Client-Rückschreiben der Wiedergabeposition, vollständige Serien-Hierarchie samt Overrides, zufällige Empfehlungsrails, kanonische Core-Poster-Overrides, Echtzeit-SSE und Geräteabnahme bleiben offen. Root-Ordner-Projektion zählt eingebettete Einzelaufnahmen dedupliziert auf der ersten Seite; vollständige Parität bei späteren Seiten mit doppelten Leaf-Identitäten ist noch nicht geprüft. Die neuen HTTP-Tests verwenden synthetische Fixtures und belegen den Client-Vertrag, nicht den Live-Server.

Eine Genre-Empfehlungsreihe wählt pro Home-Generation eine vorhandene Core-Genre-ID und behält sie beim Scrollen bei. Die Filme-/Neuaufnahme-/Empfehlungsreihe bietet bei weiteren Treffern einen navigierbaren Einstieg in die paginierte Sammlung. Keine erfundenen Empfehlungen oder Trefferzahlen. Der native Player übernimmt die explizit gewählte Position; Rückschreiben in den Core bleibt separat offen.

TV-Feedback 26.11.2026: OK auf einer Aufnahme im Suite-Browser führt nun in die interaktive Detailansicht, Rot/Play startet weiterhin direkt. Runter oder Blau aktiviert die sichtbare Cast-Leiste, Links/Rechts navigiert, OK öffnet die Personensuche. Die passive Standard-VDR-Info kann die Tasten nicht selbst übernehmen und ist weiterhin ein separater Einstieg. Keine Änderung von MainMenuHooks, Keymacros oder remote.conf.


## Nutzerfeedback: kein Browser-Login in der nativen Oberfläche

Home und Suche verlangen keine interaktive Human-Browsersitzung mehr. Weiterschauen verwendet bei nicht erreichbaren Core-Daten VDR-Resume, neue Aufnahmen sowie Genres und Ordner die bereits vorhandene native Browserprojektion. Keine neue Suchdatenbank, keine Änderung der HTTP-Authentifizierung. Native Ersatzdaten können vom Webfrontend abweichen; gemeinsame Suche, Core-Historie, zentrale Metadaten und Cover benötigen weiterhin eine transparente lokale Core-Anbindung. Nicht vorhandene gemeinsame Daten werden ausdrücklich benannt. Administrative Einstellungen bleiben getrennt.


## Native Core-Verbindung

Home und Suche nutzen ausschließlich den lokalen Unix-HTTP-Socket (`/run/vdr-suite/osd.sock`, alternativ `VDR_SUITE_LOCAL_OSD_SOCKET`). Kein TCP-Fallback, kein Browser-Cookie, keine Passwortabfrage. Die bisherige HTTP-Verbindung bleibt ausschließlich für die separat aufrufbaren Core-Administrationsfunktionen bestehen. Der Socket benötigt den passenden Core-Transport; ein AF_UNIX-Client-Vertragstest prüft echte Socket-Nutzung und die Abwesenheit von Browser-Credentials. Core-seitige Zuordnung und reale yaVDR-Abnahme sind getrennt zu belegen.

## Cinematic-Home 0.9.10 – freigegebene Gestaltung

| Aspekt | Umsetzung / Abnahme |
| --- | --- |
| Eingaben und Reihen | Bestehende native VDR-Snapshot-/Core-Rails, kein neuer Index; drei erste Reihen, sechs Karten, weitere Rails per Fernbedienung. |
| Geometrie | Gemeinsame 2:3-Kartenabmessungen, kein Zoom im Fokus; fest getrennte Live- und Fanart-Bereiche. Headless-Geometrie-/Navigationstest. |
| Metadaten | VDR-Eventidentität aus Sender, Event-ID und Startzeit; Aufnahmen über exakten nativen Dateinamen im vorhandenen lokalen Kontext. TVScraper-Fanart und optionale Mitwirkende. Keine erfundenen Daten; Bildfallback. |
| Aktionen und Paging | OK/Info/Zurück, Kanalwechsel, Timer, Wiedergabe und Sammlungen bleiben bei bisherigen Ownern. Kein Rechte-/API-Wechsel in diesem Design-Slice. |
| Performance | Begrenzte Poster-/Fokus-Caches, Fokusmetadaten erst nach kurzem Verweilen, Bilddekodierung außerhalb der Locks; lokale Minutenuhr statt Netzwerkpolling. |
| Abnahme | VDR 2.8.3/2.8.4 Build und Headless-Tests; reale Fanart-/Video-Komposition, Schriftlesbarkeit und Navigation auf yaVDR noch offen. |

Kodi/Plex bleiben UX-Referenzen für Poster-Navigation und Detailvorschau; eine aktuelle Produktgegenüberstellung ist nicht verifiziert. Maßgeblich ist das ausdrücklich bestätigte SuiteOSD-Mockup, nicht ein neues Fremdprodukt-Design.


## Cinematic-Renderer 0.9.11 – optische Korrektur

Die native Home-Oberfläche verwendet jetzt den produktiven C++-ARGB-Rasterpfad in `cinematic_home.h` für die Hintergrundbeleuchtung, weich auslaufende Rahmen, Posterkomposition und antialiaste Sidebar-Glyphen. Die fertigen Rasterflächen werden begrenzt gecacht. Die sechs 2:3-Karten in drei Reihen passen auch bei ausgeklappter Sidebar, ohne deren Navigation zu ändern. Der bisherige feste Footer entfällt; die Tastenfunktionen bleiben erhalten. Die Video-Geometrie des Aufnahmenbrowsers bleibt unverändert; Home nutzt die separate native Videoebene und die darunterliegende Fokus-Fanart. Alle bisherigen Sidebar-Aktionen bleiben sichtbar und erreichbar; die sieben beispielhaften Einträge im Mockup sind kein Auftrag, andere Funktionen zu entfernen. Raster-/Buildnachweise ersetzen nicht die echte VDR-/TV-Abnahme.

## TV-Praxistest – Korrekturen 0.9.12

| Beobachtung | Korrektur | Abnahme |
| --- | --- | --- |
| Importname `DE - Rom (2005) (US)` auf Home-Poster | TVScraper-Titel und Episode aus demselben lokalen Scraper-Aufruf wie das Poster; nativer Name nur bei fehlenden Metadaten. Exakte Aufnahme-ID unverändert. | Titel-/Fallback-Unit-Test; TV offen |
| Live-Endzeit abgeschnitten, Video unter Progressbar | Gemessene Zeittextbreite; getrennte 16:9-Video- und Textgeometrie, opake Chrome; Browser-Video unverändert. | Layout-Assertions; reale Provider-Geometrie offen |
| Grelles Blau, Poster ohne Artwork | Dunklere Hintergrundmischung, zurückhaltende Rahmen und neutraler Ersatz. | Rastertests; TV-Vergleich offen |
| Verzögerung beim ersten Öffnen | Zusammengesetzte Fokus-Fanart cachen, Fokus-Leerlauf zeichnet nur rechte Spalte, unveränderte Navigation löst keinen Full-Redraw aus. | Laufzeitmessung offen |
| Genehmigung ohne sichtbare Rückmeldung | Native Statusmeldung nach Menüpanels; bestehender Public-v1-Bootstrap-GET im dokumentierten Intervall nur bei offenem Pairing; ein asynchroner Auftrag, keine Wiederholung des Credential-POST. Speicherung und authentifizierter Readback über bestehende Verträge. | Loopback-Test pending/approved, Speicherfehler/Retry, Device-GET; reale TV-/Core-Kopplung offen |

Der Bootstrap-GET ist der vom [Core-Vertrag](https://github.com/hotzenplotz5/vdr-suite/blob/main/api/device-pairing.md) vorgesehene Statuspfad für anonyme Pairing-Token, kein allgemeines Suite-Statuspolling. Der OSD-Setup-Worker wird beim Schließen aufgeräumt; ein gerade laufender HTTP-Aufruf kann den Menüabschluss bis zu seinem Timeout verzögern. Keine Änderung an VDR-Core, Ausgabeplugin, Dateinamen, Berechtigungen oder Hostkonfiguration.

Bei Fokuswechsel ohne Scrollen der sichtbaren Reihen bleiben Hintergrund und Seitenleiste unangetastet; nur die betroffene(n) Reihe(n), die fokussierte Detailkarte und bei Übergang zu/von Live-TV dessen Fokusrahmen werden neu ausgegeben. Bei horizontaler Verschiebung wird der betreffende Streifen aus dem gecachten Hintergrund rekonstruiert. Kein vollständiger Screen-Redraw im normalen Leerlauf für neue Fanart. UTF-8-Textbegrenzung erfolgt an Zeichen- statt Byte-Grenzen; Titel und Mitwirkende erhalten lesbare Zeilen und Ellipsen, der Endzeittext eine gemessene vollständige Breite. Video-/Logo-Overlays bleiben bewusst unabhängig von der Ausgabeplugin-Implementierung; vom Sender oder Provider erzeugte Bildbalken können auf Hardware weiterhin vorhanden sein.

Das native Plugin-Setup öffnet für „Gerät koppeln“ eine eigene VDR-Unterseite. Die Suite-Skin zeichnet den vorhandenen Code prominent, Status und die tatsächlich vom Menü-Owner bearbeiteten Aktionen separat. Andere Skins erhalten die gleichen normalen VDR-Menüzeilen. Zurück führt zu den Plugin-Einstellungen; eine dort noch offene Anfrage wird weitergeprüft und erneutes Öffnen verwendet dieselbe laufende Anfrage. Kein neuer Authentifizierungs- oder Datenpfad. Die Bedienkette und der visuelle Dialog benötigen noch den realen TV-Test.

## Home-Scrollkorrektur 0.9.18 (27.11.2026)

Akzeptanz: fünf Karten je Rail, drei vollständig sichtbare Rails; Pfeil hoch/runter innerhalb des Ausschnitts ändert nur den Fokus, erst am Rand verschiebt sich der Ausschnitt weich in beide Richtungen. Horizontaler Fokus und Paging bleiben je Reihe erhalten; Live-TV, Sidebar und Kopfzeile bleiben fest. Das native OSD-Pixmap-Viewport bildet das weiche Scrollprinzip des Webfrontends nach (kein Browser, kein neuer Datenpfad). Eingaben, Counts, Titel, Metadaten, Grants und Aktionen unverändert. Die Bewegung ist auf 240 ms angelegt, ohne Datenanfragen pro Animationsframe; bei fehlender Pixmap-Funktion bleibt die statische Darstellung. Kodi/Plex sind nur UX-Referenzen; aktuelle Konkurrenzmessung nicht verifiziert. Headless-Navigation und Interpolation prüfbar; tatsächliche Bildrate, Lesbarkeit und schnelle Tastenwiederholung auf yaVDR bleiben hardwareseitig zu verifizieren.

## Home-Feedback 0.9.19

Web-Referenz: home-live-hero.js (neighborChannel, createNeighbor, renderHero); vorheriger/nächster Sender gemäß tatsächlicher VDR-Kanalliste, mit Wrap wie im Web. Native Auswahl per D-Pad und OK; das reale Video bleibt beim tatsächlich eingeschalteten Sender (kein paralleler Player). Sechs Poster bei eingeklappter Sidebar, drei sichtbare Rails einschließlich des ersten Live-Hero, beim Scrollen danach drei Poster-Rails. Public-v1 Recording-Detail und Artwork-Manifest/Binärroute werden für sichtbare öffentliche rec_-IDs automatisch auf einem Worker verwendet. Bevorzugtes Poster vor anderen vorhandenen Bildern, lokaler TVScraper nur mit nachgewiesener nativer Zuordnung. Begrenzter RAM-Cache und Invalidierung durch bestehendes Recording-SSE; keine zyklischen Netzwerkabfragen. Titel/IDs/Counts/Paging und bestehende Grants bleiben beim Core; keine neuen Rechte. Genre-/Ordnerkarten haben im aktuellen Public-v1-Vertrag keine eigenen Posterreferenzen und bleiben Textkarten. Kodi/Plex nicht erneut verifiziert. Reale TV-/Core-Abnahme offen.

Alle sichtbaren Rails werden beim Zeichnen bzw. Fokuswechsel unmittelbar in die bestehende Read-Queue eingereiht; gleichzeitig eintreffende Readbacks und Tastenereignisse führen ebenfalls zum sichtbaren Readback. Eine ausstehende Genre-Abhängigkeit unterbindet nicht das Laden anderer sichtbarer Rails. Die Web-Owner `renderGenreRail` und `renderFolderRail` zeigen Kategorien ebenfalls als Text-/Anzahlkarten; sie sind keine fehlenden Aufnahmebilder. Die Posterhöhe wurde für überlappungsfreie Überschriften leicht reduziert.

## Vollbildfläche 0.9.20

Das native Dashboard nutzt `cDevice::GetOsdSize` und `NewOsd(0,0)` bei gültiger Ausgabegröße; `cOsd::OsdWidth/Height/Left/Top` beschreiben dagegen die konfigurierten VDR-Menüränder. Die Video-Rechteck-Umrechnung nutzt den tatsächlich gewählten OSD-Ursprung. Fullscreen- und Preview-Geometrie für 720p/1080p/2160p sind headless abgedeckt; die echte Gerätekomposition beim Scrollen bleibt Hardwareabnahme. Keine Änderung an Daten, Metadaten, API, Grants oder Navigation; Konkurrenzvergleich unverändert.

## Home-Cache-Korrektur 0.9.20

Scrollen und Fokuswechsel nutzen vorhandene dekodierte Bilder. Lokale und öffentliche Poster, Rahmen, Logos, Kompositionen und Fokusbilder verdrängen einzelne LRU-Einträge statt vollständiger Caches. Poster-Arbeitsmengen sind an die tatsächliche Pixelgröße gebunden (bis 192, nominell 64 MiB pro Poster-Cache). SSE-hello/update führt weiterhin zu einem autoritativen Readback, hält aber die letzte Darstellung während der Aktualisierung. Öffentliche Artwork-IDs werden über das vorhandene Manifest verglichen; bei derselben ID innerhalb des dokumentierten 300-s-Cache-Fensters erfolgt kein neuer Binärabruf. Geänderte Bilddaten ersetzen die bisherigen erst nach erfolgreicher Dekodierung; Fehler behalten die bisherige zulässige Darstellung, explizite 401/403 entfernen den betroffenen Cacheinhalt. Autoritativ leeres Manifest löscht das betreffende Poster. Sichtbare Karten werden vor angrenzenden Rails vorbereitet. Keine neue API, kein Polling und keine Änderung an bestehenden Grants. LRU- und HTTP-Contract-Tests im vorhandenen CI; tatsächliche Ladezeit und Flackerfreiheit auf TV offen.

Identische Collection-Readbacks werden nach sichtbarer Projektion verglichen: weder ein unverändertes Ergebnis noch eine Änderung ausschließlich außerhalb des aktuellen Viewports löst einen kompletten Home-Redraw aus. Eine normale Aktualisierungsanfrage ersetzt keine bereits gültige Rail durch einen Ladezustand. Contract-Regressionen prüfen Identität, Titel und Fortschritt.

## Home-Ladegeschwindigkeit 0.9.21

Die bestehende Public-v1-Detail-/Artwork-Kette wird nicht mehr vollständig seriell je Karte ausgeführt: bis zu vier unabhängige Aufnahmen sind gleichzeitig in Arbeit, dedupliziert nach backendId/rec-ID. Sichtbare fehlende Poster haben Vorrang, benachbarte Rails werden mit freien Slots vorbereitet. Fertige Ergebnisse werden pro UI-Zyklus zusammengeführt, jede betroffene sichtbare Rail höchstens einmal neu gezeichnet. Bestehende LRU-/SSE-/Autorisierungssemantik bleibt erhalten. Keine Datumszeile auf Aufnahmepostern; Titel und Episodentitel bleiben erhalten, Wiedergabefortschritt bei Continue/Recent bleibt erhalten, EPG-Sendezeiten und Detaildaten unverändert. Keine neue API oder Berechtigung, reale Latenzmessung auf dem TV offen.

## Live-TV-Karussell 0.9.22

Geprüfter Web-Owner `web/frontend/home-live-hero.js`: `selectOffset`, `neighborChannel`, `render`, `bindHeroInteractions`; Auswahl startet keine Wiedergabe, Nachbarn zirkulär, Watch separat. Native Umsetzung verwendet die vollständige bestehende VDR-Kanalliste und EPG-Projektion, stabilisiert Auswahl über Snapshot-Refresh per Kanalnummer, nutzt OK für den bestehenden VDR-Senderwechsel und schaltet nie beim Browsen um. Hoch auf Hero erreicht Sidebar; unten unveränderte Rails. Keine zusätzliche API, Rechte oder Player. Unit-Navigation deckt Mehrfachschritte, Wrap, leere/einzelne Liste, Rückkehr und Sidebar ab; echte Video-/Fernbedienungsabnahme und Konkurrenzmessung offen.

## Historische Umfangskorrektur des Maintainers (07.12.2026; Home-Ausschluss am 10.12.2026 abgelöst)

Home-Rail-Parität gilt für Live-TV, EPG und Recording-Discovery/Historie; Musik- und Bilder-Home-Rails sind ausdrücklich nicht Teil der TV-Abnahme. Eigene Sidebar-Einstiege erhalten: Musik über natives `mp3`-MainMenuAction (VDR `cRemote::CallPlugin`), Bilder über die vorhandene native `image_next`-Galerie. Die bisherige Galerie-/Karussellansicht bleibt erhalten. Keine Änderung der Webfrontend-Funktionen. Keine Home-Katalogabfragen dieser Addons. Abnahme: beide Einstiege per D-Pad/OK; bei nicht geladenem optionalem Plugin verständlicher Hinweis, bei vorhandenem Plugin dessen bestehender Menü-/Player-Owner; keine Duplizierung. Reale VDR-/TV-Abnahme offen.

### 10.12.2026 Home presentation correction

Explicit Core device history DTOs (`ContinueWatchingApiRuntime.cpp`, `6ea58a8`) supply flat title/subtitle and recording identity. The existing recording-detail contract provides canonical series title, season, episode and episode name. Home title/caption now uses these canonical details for both history rails without changing progress, resume or scope. Exact artwork precedes optional detail and keeps existing private cache, SSE and native playback owner. Sidebar hidden/icon/expanded is a TV-specific navigation adaptation; seven/six columns with unchanged portrait aspect. Native CI screenshot/real TV acceptance pending.

### ZAP.3 – native Live-Hero-Auswahl

Bewusste beauftragte Abweichung vom Web-Hero (selectOffset / neighborChannel / Watch): bei aktivem nativem LivePreview schaltet die beruhigte horizontale Auswahl real über VDR, ohne Home zu verlassen; OK bleibt Vollbild, ohne skalierbare Vorschau bleibt der alte OK-Pfad. Keine neue Datenquelle oder API, identische native Kanalreihenfolge und IDs, EPG-/Timeraktionen unverändert. Native Geräteverfügbarkeit entscheidet, keine zusätzliche Rechteprüfung. TV-Bild, Audio, schnelle Wechsel und Aufnahmepriorität sind real abzunehmen; Kodi/Plex nicht erneut verifiziert.

## HOME.MEDIA (10.12.2026)

Der Ausschluss zusätzlicher Home-Rails ist revidiert. Die tatsächlich vorhandenen fünf Music-Rails und eine Image-Rail sind funktionale Referenz; siehe [Owner- und Akzeptanzmatrix](home-media-integration.md). Browser-eigener Hörverlauf ist nicht automatisch nativer VDR-Verlauf. Die Foto-Source-ID des Core ist nicht nachgewiesen identisch mit einem image_next-Quellindex. Sidebar, Galerie und bestehende native Wiedergabe bleiben unverändert. Produktcode, Build, CI und TV-Abnahme dieser Erweiterung noch NOT_VERIFIED.

## Home genre artwork (11.12.2026)
Maintainer requests the existing Web genre motifs rather than text-only Home cards. The ten individual SVG files and six-cell sprite already installed by Core `mk/install.mk` are reused from `ChannelLogoRoots()/vdr-suite-brand`, matching `web/frontend/recordings2-folder-artwork.js` and canonical genre IDs at Core `8fc9d6b1b2714307224bf0359ddbf75886cf36df`. Missing/unsupported motifs retain a subdued coloured card; title/count, identity, selection and navigation are unchanged. Existing bounded Home poster jobs and cache decode off the OSD thread. MP3 cover reads retry temporary native owner BUSY in the existing worker; successful small covers are enlarged, absent and invalid cover bytes are distinguished. No Core, output, playback or provider changes. Unit fixtures added; real TV acceptance pending.

## Shared genre artwork correction (11.12.2026)

Home uses the individual Core film and music SVGs in the existing installed
`channel-logos/vdr-suite-brand` directory, with canonical film IDs and
presentation-only music tag aliases. The existing poster worker, focus,
geometry and navigation are retained. The generic SVG is the unknown-genre
fallback; missing assets degrade to the existing matte. Native decoding,
build, package and physical TV acceptance are not yet verified. This change
does not establish a fix for missing native album covers.
