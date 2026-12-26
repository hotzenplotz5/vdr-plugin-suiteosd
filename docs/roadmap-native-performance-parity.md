# Native Performance-Parität mit dem Webfrontend

Stand: 24.12.2026 – Maintainer-Auftrag. Teilroadmap zu OSD.PERF und MP.6.10f.4. Ziel ist eine mindestens gleich schnelle native Anzeige realer Inhalte wie im bestehenden Webfrontend, nicht nur eine schnellere erste leere Fläche. Diese Arbeit hat Vorrang vor MP.7–MP.14; die Funktionsbasis der Videothek bleibt erhalten.

## Ausgangslage und Reihenfolge

- Reale TV-Abnahme: SuiteOSD mpapi7 / Produktcode f9a947d, VDR 2.8.4 / ABI 14. Nach Core-Update fc96309: Film-Cover, Fanart und Cast mit Portraits sichtbar, Detailansicht laut Owner sehr schnell. Videothek-Grid auch warm verzögert; Home-Rails und Aufnahmen-Cover laut Owner gegenüber Webfrontend ebenfalls deutlich langsamer. Vergleichbare quantitative TV-Messwerte fehlen.
- Produktcode f9a947d: sechs native Regressionstestgruppen zuvor bestanden, Cache-/HTTP-Regression und yaVDR-Build bestanden, Native VDR 2.8 build and artwork tests [Run 51569176102](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/51569176102) erfolgreich. Kein Nachweis der Performance-Parität.
- Core fc96309: native TV-Funktion mit Artwork/Cast beobachtet; lokale Core-Regression/Binary-Build bestanden. Legacy-Installer-Korrektur 12798fe und interner Movie-Match-Cache 3517d95 sind getrennte Folgeänderungen; der letzte Cache-Kandidat ist noch nicht auf yaVDR gebaut/abgenommen. Kein Neubau des bereits geprüften Basiskandidaten.
- SuiteOSD 050f606: Korrektur des Fast-Dispatch bei laufenden Videothek-Bild-/Cast-Workern; vollständiger Build/TV noch offen. [Run 51590960192](https://github.com/hotzenplotz5/vdr-plugin-suiteosd/actions/runs/51590960192) war bei Erhebung in progress, nicht als grün werten.
- Funktionaler Merge-Checkpoint am 24.12.2026 freigegeben und vollständig als Fast-Forward integriert: Core fc96309, VAAPIVideo 7388721, SuiteOSD f9a947d. Der Core-OpenAPI-Inventarfehler wurde auf main mit c0f1e2c korrigiert (128 Pfade, 152 Methoden, 38 Guard-Regressionen PASS); der separate ZapCache-Paketverfügbarkeitsfehler ist nicht durch diese Änderung behoben. Die VAAPI Post-Merge CI ist grün; SuiteOSD/Core Post-Merge CI noch nicht vollständig bestätigt. Arbeitsbranches bleiben für NP erhalten; keine Installation oder Neustarts.
- NP.0: Messlauf auf ausdrücklichen Maintainer-Wunsch zurückgestellt; keine Blockade der Implementierung.
- NP.1a Core [4f2fa67](https://github.com/hotzenplotz5/vdr-suite/commit/4f2fa676c8df2b4aca6127c1f054bb115a4ee683): bestehender Grant-Hash mit separater Device-/Credential-Identität, nur autorisierte GET-Aufnahmeprojektionen (Genres, Serien-Genre, New/Movies/Folders), keine neuen Zugriffsrechte. Browser- und Device-Scope-Vertragstests lokal extrahiert aus bestehenden HTTP-Tests mit Original-Headern PASS; komplette Core-Integration noch offen.
- NP.1b Native HTTP: übernimmt eindeutige Home-Backend-/Recording-Scope-Header des aktuellen erfolgreichen Public-v1-Reads, prüft Backend und Hashformat, verwirft fehlende/doppelte/ungültige Proofs und löscht alten Proof bei Fehler. Isolierter Headerparser PASS; vollständiger HTTP-Test `make check-core-admin-http` auf yaVDR für d0f17da PASS (24.12.2026), kein Neubau/keine Installation. Core-Integration noch offen.
- NP.2a: prozessweiter Warmstart für New/Movies im bestehenden NativeHomeCache, höchstens zwei kompakte First-Page-Projektionen à 12 Karten. Gültiger Recording-Scope und identische Device-/Profil-/SSE-Fence zwingend, 5 Sekunden Proof wie im Webfrontend, Refresh vor Ablauf nur bei sichtbarer Rail. Bestehende Closed-Menu-Priming-Abfragen nutzen nun dieselbe Seitengröße; nur sechs Cover vorladen. Sichtbare exakte Cover direkt aus dem 32-MiB-Rastercache per nicht blockierendem Try-Lock (keine Dekodierung/HTTP bei Hit), normale Worker bei Miss. SSE Hello/Update/Gap/Resync/Disconnect, Grant-/Credential-/Profilwechsel, verspätete Readbacks, fehlende Proofs und Ablauf verhindern Wiederverwendung. Lokaler erweiterter Video-/Cache-Test PASS; yaVDR `make check-core-admin-http` und `NATIVE_HOME_PROJECTION_CACHE`, Video-/Cache-Regression für 4bf6d44 ebenfalls PASS (24.12.2026), kein Neubau/keine Installation. Plugin-Build und TV noch offen.
- NP.2b: New, Movies, Genres, Ordner und Serien nutzen denselben prozesslokalen Projektionscache. Zusammengeführte Verzeichnis-/Serienseiten tragen nur bei vollständiger, durchgehend gleicher autorisierter Recording-Scope den Proof weiter; fehlende/abweichende Proofs bleiben online-only, ohne Änderung ihrer bisherigen HTTP-Darstellung. LRU höchstens fünf Seiten und insgesamt 256 Karten einschließlich verschachtelter Kinder, keine gekürzten Navigationstrees; größere Projektionen verbleiben im bisherigen Online-Pfad. Retention bis 60 Sekunden, aber Anzeige nur unter aktuellem maximal fünf Sekunden altem Proof aus einer tatsächlichen erfolgreichen autorisierten Aufnahmeabfrage im identischen Device-/Profil-/SSE-Kontext. Andere autorisierte Rails können diesen Proof erneuern; Cache-Hits verlängern ihn nicht. Bei Schließen nur bei abgelaufenem Proof und noch vorhandenem Working Set das bestehende Closed-Menu-Priming erneut anfordern. Erweiterter lokaler Cache-/Video-Test PASS; HTTP-Mock ergänzt um identische, abweichende und fehlende Proofs auf Folgeseiten, yaVDR `make check-core-admin-http` für 7b42a11 PASS (24.12.2026), kein Neubau/keine Installation. Plugin-Build und TV NOT_VERIFIED. EPG, persönliche History und beliebige Genre-/Ordner-Unterabfragen haben keinen entsprechenden aktuellen Device-Proof; ihre bestehenden Ladepfade bleiben unverändert. Große Ordner/Serien und der Aufnahmenbrowser verbleiben für die kompakte Darstellung in NP.3; keine nachgewiesene Performance-Parität.
- NP.3a: native Aufnahmebrowser-Karten vom bisherigen Einzelworker auf höchstens vier sichtbare Jobs (Home-Fallback weiterhin einer) erweitert; fokussierte Karte zuerst, identische Dateinamen nicht erneut enqueuen. Bereits exakt lokal gematchte Metadaten aus Genreabfrage, Detailansicht und Home-Detailreadback in vorhandenen 48-Einträge-/16-MiB-RecordingMeta-Arbeitscache übernehmen. Artwork-only-Read bei diesen bereits bestätigten Bindungen via bestehender autorisierter Recording-Artwork-API, keine erneute Titel-/Detailabfrage; kein Cachehit allein auf älterem Metadatenstand. Neu bestätigte exakte Detail-Referenzen dürfen vorhandene browsergroße Raster im bestehenden 32-MiB-PrivateArtworkCache wiederverwenden (eigene Variante, unveränderte Cache-Control-/Epoch-/Credential-Grenzen). Lokaler Worker-/Identitäts-/Video-/Cache-Test PASS; vollständiger Plugin-Build und reale TV-Abnahme offen. Unbekannte native Aufnahmen brauchen weiterhin die kanonische Suche und exakte Detailprüfung; Serien-/Genre-/Ordner-Bulkpfade ohne per-Karte-Identitätsauflösung bleiben NP.3b. Keine Titelheuristik zur Wiedergabe-/Löschbindung, kein neuer Grant oder Core-Endpunkt.
- NP.3b: Core-Patch gegen 180843b24 auf yaVDR angewendet; ursprüngliche Core-Regressionen und Daemon-Build laut Maintainer PASS (24.12.2026), keine Installation/Neustarts. Sechs Range-Loop-Compilerwarnungen separat korrigiert; erneuter Core-Test auf yaVDR offen. SuiteOSD fordert `nativeMatch=1` für lokale Recording-Karten in Genres, Serienmitgliedern, Ordnern, New, Movies und Filmreihen an, prüft 64-stelligen Hex-Nachweis und exakte native Gleichheit, übernimmt kompakte Titel/Episode/Artwork-ID in bestehende Worker/Caches. Kein Detail-GET zur Identitätsauflösung bei erfolgreichem Match; fehlende/ungültige Proofs verwenden die bisherige autorisierte Detailabfrage. Ältere Core-Parser mit HTTP 400 invalid_request erhalten dieselbe autorisierte Abfrage ohne Zusatzparameter; 401/403 lösen keinen Fallback aus. Keine Titelbindung, keine neuen Cache-Budgets, Grants oder Endpunkte. Explizit geöffnete Rich-Details und bestehende Serien-Reparatur bleiben separat. HTTP-Mock ergänzt um request-genaue N+1-Regressionen; lokaler Recording-/Video-/Cache-Test PASS, HTTP-Testquellsyntax PASS, HTTP-Ausführung lokal ohne json-c-dev nicht möglich. Vollständiger Build, erneute Core-Tests, HTTP-Mock-Ausführung und reale TV-/Performance-Abnahme auf yaVDR NOT_VERIFIED.
- Die neue Teilroadmap erweitert die bereits freigegebene Performance-Vorgabe; sie ersetzt nicht die bestehenden Sicherheits-, API-, Layout-, Wiedergabe- oder Abnahmeregeln.

## Tatsächlicher Unterschied zum Webfrontend

| Pfad | Web-Owner | Native-Owner / belegter Engpass |
| --- | --- | --- |
| Home-Rail-Projektionen | Core `core/http/include/HomeCacheScope.h`, Web `web/frontend/platform/home-cache-runtime.js`: kompakte Projektionen, opaque Backend-/Account-/Grant-Scope, Session-Fence und SSE-Cursor, begrenzte Vorschau/Prefetch | Ursprünglich nur Worker-lokale no-store-Projektionen und erneute GETs beim Öffnen. NP.1/NP.2a übernehmen nun nachgewiesene private New-/Movies-Projektionen mit kurzer Live-Fence und begrenzte Genre-/Ordner-/Serienprojektionen bei identischem Scope; große Verzeichnisse folgen in NP.3. |
| Aufnahmenordner | Public-v1-Projektionen mit Recording-ID und bevorzugter Artwork-ID, `recordings2-shared.js`, `recordings2-folder-dom-cache.js`: Wiederverwendung vorhandener Poster-Knoten (3 Ordner, max. 200 Aufnahmen pro Ordner) | `metaFor` / `readCanonicalRecording`: ein Karten-Worker, je unbekannter Karte ggf. globale Suche, exakter Detail-Nachweis und Artwork. OSD-gebundener `recordingMeta`-Arbeitscache; der native Wiedergabe-Nachweis muss erhalten bleiben. |
| Videothek | Dateiimport nutzt bestehenden Metadata-Resolver, im Batch temporäre Promise-Wiederverwendung (`modules/media-import.js`); keine belegte identische native Dateivideothek im Web. | Lokale Dateinamen werden pro sichtbarem Film aufgelöst. Rastercache vorhanden, aber Zuordnung zur exakten Kandidatenreferenz erfordert erneuten Resolver. Core-interne gematchte Filmtitel können künftig TMDb-Suchen sparen; das ist nicht bereits eine vollständige warme Darstellung. |
| Artwork | Browser-Bild-/DOM-Wiederverwendung und bestehender Private-Cache mit Cache-Scope/Validator und Invalidierung | `PrivateArtworkCache` (32 MiB), `NativeHomeCache` sowie lokale Rastergrenzen vorhanden. Unterschiedliche Rastergrößen/Varianten und erneute Identitätsauflösungen kosten Arbeit. Exakte Asset-/Backend-/Profilidentität weiterhin zwingend. |

## Arbeitspakete (in dieser Reihenfolge, bestehende Tests/Owner wiederverwenden)

| ID | Konkrete Umsetzung | Beobachtbare Abnahme |
| --- | --- | --- |
| NP.0 Messbasis | Bestehende `HOME_TRACE`, `HOME_HTTP`, `HOME_RAIL_FRAME`, `HOME_PERF*`, `VIDEO_*` und Web-Performance-Fixtures verwenden; gleiche Bibliothek, gleiche Rail/Ordner, gleiche sichtbare Karten, TV-Auflösung und Wiederholungsfolge. Logische Frame-Zeit und physische Sichtprüfung trennen. | Vorher-/Nachher-Profil pro Home-Rail, Aufnahmeordner, Videothek und Detailrückkehr; kalt vs warm, erstes echtes Cover, vollständige sichtbare Bildreihe, D-Pad-Latenz, Request-/Decode-Zahl, Worker-Wartezeit, RAM. Fehlende Messwerte NOT_VERIFIED. |
| NP.1 Gemeinsamer autorisierter Cache-Vertrag | Das vorhandene Core-HomeCacheScope-/Grant-/Backend-/SSE-Konzept gezielt auf gekoppelte Geräte adaptieren, vorhandene Device-Credentials und resolved grants statt Browser-Cookie-Imitation. Nur explizit zulässige kompakte Ansichtsprojektionen unter gültigem Proof behalten; no-store anderer Antworten unverändert. Kein neuer Grant, keine neue Fach-API oder paralleler Cache-Dienst. | Native und Browser haben getrennte nachweisbare Scopes; 401/403, Grant-/Profil-/Backendwechsel, SSE-Verbindungsgrenzen invalidieren exakt betroffene Inhalte. Bestehende Autorisierungstests plus neue Geräteparität. |
| NP.2 Home-Rails sofort anzeigen | Vorhandenen `NativeHomeCache` statt neue Cache-Architektur für autorisierte, begrenzte kompakte Rail-Projektionen und vorhandene Raster nutzen; Worker-Präparation schon bei geschlossenem Home, keine erneute Übertragung/Dekodierung unveränderter gültiger Karten beim OSD-Wechsel. Autoritativer Refresh asynchron und sichtbare Rail zuerst. | Warmes Home zeigt tatsächliche Karten/Cover aus vorhandener gültiger Projektion; kein Blinken/Leeren vor identischem Refresh. Bestehende EPG, Neuaufnahmen, Filme, Serien, Genres, Ordner und Weiterschauen vergleichen. |
| NP.3 Aufnahmenordner ohne N+1 | Bereits vorhandene kompakte Core-Paging-/Ordner-/Genre-Projektionen und bevorzugte Artwork-IDs für die Darstellung wiederverwenden. Titel-/Bilddarstellung von der exakten nativen Wiedergabe-Bindung trennen; Native-Match-Nachweis bei tatsächlicher Aktion beibehalten, keinen globalen Suchscan pro sichtbarer Karte. Keine Änderung nativer Aufnahmeaktionen. | Sichtbare Karten laden progressiv statt serieller Suche→Detail→Bild je Karte; warme Ordner bleiben bei Zurück/Navigation sofort sichtbar. Native Pfad-/Backend- und Wiedergabegrenzen unverändert. |
| NP.4 Videothek sofort warm | Lokale Dateiinventar-/Identitätsänderungen exakt erkennen, vorhandenen Core-Metadata-Owner und dessen gematchte Ergebnisse nutzen. Autorisierte Kandidaten-/Artwork-Projektion nach NP.1, vorhandenen PrivateArtworkCache und sichtbare Raster wiederverwenden, nur geänderte/unbekannte Dateien asynchron auflösen. Fast-Dispatch-Fix integrieren. | Gleicher Ordner beim zweiten Öffnen: gültige Cover sofort verfügbar, keine neue TMDb-Suche für unveränderte Treffer innerhalb gültiger Wiederverwendung, neue/umbenannte Datei korrekt; Fanart/Cast/Portraits unverändert. |
| NP.5 Ressourcen/Fehler/Interaktion | Bestehende Rasterbudgets und LRU beibehalten, keine Kopien/Dekodierung bei exakt gleicher Variante; sichtbare Jobs, Fokus, begrenztes Prefetching, koaleszierte Readbacks/Redraws; langsame/fehlerhafte Quelle isolieren. | Kalt-/Warm-/Offline-/Reconnect- und Profilregressionen, RAM-Peak und D-Pad mindestens auf bisherigem Stand. Kein blockierender OSD-Thread. |
| NP.6 Zusammengefasste Integration und TV | Vorhandene native Build-/HTTP-/Cache-Regressionen, betroffene Core-Tests, bestehende CI für konkret vorgesehenen Merge-Head; Paketinstallation sinnvoll bündeln, Core- und VDR-Neustarts nur wenn nötig, Aufnahmeschutz und Rollback. | Vergleichbare Web-/TV-Messungen und reale Sichtprüfung; Performance-Parität nicht aus Build oder HTTP 200 ableiten. Kein Abschluss bei belegter Verschlechterung; danach MP.7. |

## Grenzen

- Kein neuer persistenter Metadatenbestand/zweite Datenbank, kein zweiter TMDb-Client, keine Kopie des Browsers in C++, keine fremde Playback- oder Aufnahme-Ownership.
- Gültige private Bildraster und ausdrücklich autorisierte Ansichtsprojektionen sind unterschiedliche Cache-Objekte; ein Rasterhit beweist keine aktuelle Zugriffsberechtigung. Expliziter Widerruf entfernt unzulässige Daten. Keine pauschale Speicherung von no-store-Details.
- Quantitative Ziele werden aus dem realen Web-Referenzlauf abgeleitet; keine erfundenen Zeitwerte und keine behauptete Gleichheit ohne vergleichbare Messung.
- Die Arbeitspakete sind Entwicklungsreihenfolge und Messanforderungen, keine zusätzlichen Freigabe- oder Laufzeit-Gates.

### NP.3b – yaVDR-Abnahme vom 24.12.2026

- Core- und SuiteOSD-Regressionstests sowie Builds: PASS.
- Gemeinsame Installation und Neustarts: PASS.
- 120 Sekunden reale TV-Navigation: 99 erfolgreiche
  kompakte Identitaetsaufloesungen, 0 zusaetzliche
  Detail-GETs dieser Worker, keine protokollierten Fallbacks.
- COMPACT_N_PLUS_1_SAMPLE=PASS.
- Alle beobachteten HTTP-Abfragen erfolgreich.
- Erste Bildausgabe kalt 78,2 ms, warm 71,2 ms.
- Erstes gueltiges Cover-Readback kalt 87,1 ms,
  warm 81,2 ms.
- Durchschnittliche Navigation kalt 31,8 ms,
  warm 26,5 ms.
- Maintainer-Abnahme: sehr schnell, praktisch sofort.
  Ausnahme: Videothek (NP.4).
- RSS-Anstieg von 611 auf 963 MiB: weitere Untersuchung
  unter NP.5; kein nachgewiesenes Speicherleck.
- NP.3b Performanceziel erreicht.
- NP.4 Videothek-Warmstart bleibt offen.
- Kein direkter NP.3a-Vergleich und keine separate
  Wiedergabeabnahme durch diese Messung.

### NP.4a – Dateizuordnung und erster Bildaufbau

- Der Verzeichnisworker erfasst Pfad, Gerät, Inode, Größe, mtime und ctime mit Nanosekunden per lstat. Der bestehende Ansichtscache unterscheidet damit auch gleichnamige Filme. Die Wiedergabe prüft weiterhin den Pfad separat.
- Sichtbare fehlende Aufträge starten vor dem ersten Flush. Abgelaufene Einträge werden beim Zeichnen und bei Detailaufträgen verworfen. Fast-Dispatch für laufende Worker ist bereits enthalten.
- Lokaler C++17-Test VIDEO_INVENTORY_IDENTITY prüft Wiederholung, Umbenennung, Größenänderung und Austausch mit gleicher Größe und mtime. Plugin-Build und TV-Messung offen.
- NP.4b offen: autorisierte kompakte Filmprojektion über das Schließen hinaus. Der bisherige Resolver-Aufruf liefert dem Client keinen eigenen Wiederverwendungsnachweis. Kein Übertragen des Recording-Scope auf Filmkandidaten. Warmstart und Zahl der Resolver-Aufrufe nach erneutem Öffnen noch zu messen.

### NP.4b – Sichtbare Poster und Wiederverwendung innerhalb der Ansicht

- NP.4a auf yaVDR getestet und gebaut, keine Installation. Core eca14201b verwendet in MetadataController bereits MovieMetadataMatchCache. Die API verlangt für private Raster eine aktuelle autorisierte Kandidatenauflösung. Resolver-JSON bleibt no-store.
- Liste lädt Titel ohne unsichtbare Poster. Details fordern das ausgewählte Cover an, das Raster die sichtbaren Cover. Beim Wechsel wird der Treffer derselben Ansicht nur bei gleicher Datei, gültigem Profil, Artwork-Epoche, gleichem Credential-Scope und unveränderter Laufzeit übernommen. Ausstehende Karten starten vor dem Zeichnen nach einer Navigation oder einem Worker-Ergebnis.
- HOME_TRACE unterscheidet video_resolve_start/end, video_view_match_reuse und video_artwork_cache_hit/miss. VIDEO_VIEW_POSTER_REUSE prüft Bedarf und Gültigkeit. Erneutes Öffnen nach Schließen fordert weiterhin die Autorisierung beim Core an. TV-Latenz und Zahl der tatsächlichen Provider-Suchen bleiben offen.

### NP.4c – Teilaktualisierung des Videothek-Rasters

- NP.4b auf yaVDR gebaut, installiert und 120 s gemessen. Zweimal sechs Einträge, zwölf Resolver-Aufrufe im Kartenpfad (Median 101,58 ms, Maximum 301,66 ms), fünf Poster aus dem Cache, fünf HTTP 200 mit Bild und zwei Ergebnisse ohne Bild. Die 5/35 Cache-Treffer über alle Varianten messen keine reine Posterquote. Keine Aussage über die Zahl externer TMDb-Suchen.
- Bei Karten-Readbacks nur betroffene sichtbare Kacheln gemeinsam zeichnen und einmal flushen. Fokuswechsel, Seitenwechsel, Scope-Wechsel und Details behalten vollständige Darstellung. Keine zusätzlichen Raster oder Worker.
- HOME_TRACE trennt video_poster, video_portrait und video_backdrop mit _hit/_miss. video_inventory_begin, video_grid_cell und video_grid_update_begin/end markieren Inventar und Zeichenarbeit. Regressionen VIDEO_GRID_PARTIAL_PAINT und VIDEO_ARTWORK_VARIANTS lokal bestanden. Build, TV-Sichtprüfung und Vergleich offen. Wiederautorisierung nach Schließen bleibt erhalten.

### NP.4c Abnahme und NP.5a – Speicher der Videothek

- yaVDR NP.4c, 24.12.2026: vier Öffnungen, kalt erstes/letztes Rasterupdate 260,4/556,5 ms, warm 57,2–58,5/198,1–199,6 ms. Warm 15 von 15 Posterzugriffen aus dem Cache. Maintainer-Abnahme „Sehr schnell“. Sechs Resolver-Aufrufe je Öffnung bleiben, NP.4d zurückgestellt.
- 706432 KiB RSS für VDR einschließlich aller Plugins. Diese Einzelmessung belegt kein Leck.
- NP.5a erstellt die Porträtzuordnung im Cast-Worker und übergibt die Raster per Move an den bestehenden Cache. Die Detailansicht greift beim Zeichnen direkt auf diese Zuordnung zu. Die Budgetprüfung nutzt die Kapazitäten derselben Pixelpuffer.
- Bei aktivem PERF zeigt VIDEO_MEMORY die Rasterbytes der Ansicht beim Öffnen, vor und nach dem Schließen sowie beim direkten Home-Ende. view_peak ist der bei Flushes erfasste Höchstwert, private_shared der gemeinsame private Bildcache. Freigabe der Ansicht bedeutet keine garantierte Rückgabe des Speichers an das Betriebssystem.
- VIDEO_PORTRAIT_STORAGE und check-detail-model lokal bestanden. Plugin-Build, wiederholte TV-Zyklen mit demselben Film und Vergleich von RSS, Rasterbytes und D-Pad noch offen.

### NP.5b – EPG-Änderungen bündeln

- NP.5a auf yaVDR installiert. Acht Öffnungen, sechsmal explizit freigegebene Ansichts-Raster mit jeweils 0 Byte Rest, zweimal direktes Home-Ende. Gemeinsamer Cache 13,59 MiB. RSS desselben VDR nach 838,8 MiB wieder 424,5 MiB. Keine eindeutige Zuordnung des Peaks.
- 441 snapshot_submit und 260 native_snapshot_unchanged_view in 180 s. Beiträge einzelner Auslöser bisher unbekannt. Nur EPG-Folgeänderungen im 750-ms-Fenster bündeln, letzten Stand beim nächsten Pump nach Ablauf übernehmen. Sofortige native Ereignisse und Timer bleiben unabhängig möglich. Keine periodischen Reads ohne Änderung.
- PERF zählt native_schedule_change, native_refresh_schedule und native_refresh_immediate. NATIVE_SCHEDULE_COALESCING lokal bestanden. Auswirkung auf Snapshot-Anzahl, Scraper-Aufrufe, RSS und Navigation auf yaVDR offen.

### NP.5b – yaVDR-Praxistest am 24.12.2026, 119298f

Tests, Plugin-Build und Installation erfolgreich. VDR neu gestartet, Core unverändert. Alle drei geprüften Dienste am Messende aktiv.

| Messwert über 180 Sekunden | NP.5a | NP.5b |
|---|---:|---:|
| Snapshot-Aufträge | 441 | 69 |
| Unveränderte Ansichten | 260 | 3 |
| Native Bildaufträge | 282 | 36 |
| Scraper-Aufrufe | 273 | 22 |
| Dekodierungsversuche | 412 | 123 |
| Worker-Starts | 872 | 177 |
| RSS-Maximum der Stichproben in MiB | 838,8 | 661,7 |

88 EPG-Änderungen beobachtet, 62 EPG-Aktualisierungen und 7 unmittelbare Aktualisierungen erfasst. Unterschiedliche reale Nutzung und EPG-Last begrenzen den Vergleich. Die Differenzen lassen sich nicht allein der Bündelung zuschreiben.

- RSS des VDR-Prozesses in den letzten 30 Sekunden von 660,0 auf 327,8 MiB gesunken. Bei allen fünf gemessenen Freigaben blieben 0 Byte Ansichts-Raster. Keine Aussage über Langzeitlecks.
- Erste Ausgabe kalt 91,3 ms, warm 25,0 und 64,9 ms. Maximaler D-Pad-Wert 64,6 ms bei insgesamt 18 Eingaben.
- Ein langsamer search_submit. Bei Wiederholung separat untersuchen. Offline-, Reconnect- und Profilwechseltests bleiben für NP.5 offen.

### NP.5c – Offline, Wiederverbindung und Profilwechsel (25.12.2026)

- NP5C_OFFLINE_RECONNECT_PROFILE prüft Verbindungsabbruch, Profilwechsel im Offlinebetrieb, frischen autorisierten Abruf, verspätete Antwort des alten Profils und erneuten Verbindungsabbruch. Die alte Antwort darf die neue Ansicht weder ersetzen noch invalidieren.
- Lokaler Cache-Regressionstest bestanden. Bestehende HTTP-/SSE-Tests und Plugin-Build auf yaVDR noch zu bestätigen. Keine produktiven Zugangsdaten geändert. Kein realer Netzausfall simuliert.

NP.5c am 25.12.2026 auf yaVDR: Cache-, HTTP-/SSE-, Credential- und Browser-Tests bestanden. make meldete keinen Neubau. Keine produktive Netzunterbrechung durchgeführt.

### NP.4c / MP7 – Kein pauschales Cover-Neuladen im geöffneten Raster

- TV-Befund: nach etwa 30–60 s erneutes Laden der Videothek-Cover und
  Metadaten. Der Code invalidierte das gesamte lokale Film-Working-Set
  bei jeder Recording-SSE-Revision (auch Reconnect/Hello); der kurze
  Poster-Retry löschte außerdem den bereits autorisierten Titel-Match.
- Recording-SSE-Projektionen bleiben separat invalidiert. Die lokale
  Videothek behält ihr Working-Set bei unverändertem Profil und
  Artwork-Epoch; explizite Denials, Profilwechsel und echte Epoch-Wechsel
  verwerfen weiterhin Raster und Jobs. Lokale Dateischlüssel und
  Speichergrenzen unverändert. Kein neuer Cache oder Core-Endpunkt.
- Fehlende sichtbare Poster separat nach 30 s versuchen; den Match unter
  der bisherigen Credential-/30-min-Grenze wiederverwenden. Fehlende
  Matches nach 5 min, erfolgreiche Matches nach 30 min erneut prüfen;
  fehlgeschlagene Refreshs mit identischem Credential-Scope behalten
  die letzte erfolgreiche Anzeige im geöffneten View. Kein erneutes
  Abrufen oder Dekodieren erfolgreicher Cover bei normalen SSE-Updates.
- Beim autorisierten Refresh bleibt ein vorhandenes Raster derselben
  exakten Kandidatenreferenz während des Abrufs und bei transientem
  Fehlschlag sichtbar. Geänderte Referenzen werden nicht übernommen;
  unveränderte Readbacks lösen keine neue Kachelzeichnung aus.
  Keine Ausweitung über das Schließen hinaus; HTTP-Cache-Control und
  erneute Autorisierung bleiben unverändert.
- Regression VIDEO_COVER_REFRESH: 30/60/90 s, fehlendes/deferred Poster,
  Retry- und Match-Fristen, Credential- und Epoch-Wechsel.
  Vollständiger Build/TV-Abnahme offen.


### NP.4c / MP7 – Abschluss am realen TV (26.12.2026)

SuiteOSD 1841c309 / VAAPI 500a789: Build und TV-Darstellung bestätigt.
Maintainer bestätigt unveränderte Cover-/Bookmark-Anzeige nach zehn Minuten
und abschließend den manuellen MP7-Test mit „Pass“. Keine zusätzliche
quantitative Performance-Messung für den Kartenstil behauptet.
Die Main-Freigabe gilt für den getesteten Stand; übrige NP-Ziele bleiben
wie oben dokumentiert.
