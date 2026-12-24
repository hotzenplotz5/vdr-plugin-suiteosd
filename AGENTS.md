# SuiteOSD – verbindliche Agenten- und Repository-Regeln

## Verbindliche Maintainer-Vorgabe: ressourcen- und creditsparend arbeiten

- Verwende standardmäßig Instant.
- Nutze vorhandene Erkenntnisse und bereits geprüften Quellcode.
- Vermeide wiederholte Repository-Analysen und unnötige Toolaufrufe.
- Führe umfangreiche Builds und Tests auf meinem yaVDR aus, statt in deiner Umgebung.
- Erstelle gezielte, vollständige Patches statt wiederholter Diagnoseblöcke.
- Nutze aufwendigere Denkmodelle ausschließlich dann, wenn die Aufgabe anders nicht zuverlässig lösbar ist.
- Frage mich vorher, wenn dafür ein Modellwechsel oder zusätzlicher kostenpflichtiger Verbrauch erforderlich wäre.
- Arbeite trotzdem eigenständig bis zur tatsächlichen Implementierung weiter.
- Qualität, Sicherheit und bestehende AGENTS.md-Regeln bleiben verbindlich.

Gilt verbindlich für alle Assistenten und Agenten im gesamten Repository
`hotzenplotz5/vdr-plugin-suiteosd`, einschließlich Entwicklung, Tests, Doku,
Build, Paketierung und Operator-Anweisungen. Keine bloßen Empfehlungen.

Grundlage: [VDR-Suite AGENTS.md](https://github.com/hotzenplotz5/vdr-suite/blob/main/AGENTS.md),
abgeglichen am 26.11.2026 (Blob `55555d95e64159c62dd2b2a7d5c0f56834dc1529`).
Allgemeine Regeln sind auf das native VDR-Plugin übertragen; neuere konkrete
Maintainer-Entscheidungen haben Vorrang vor historischen Implementierungsbeschreibungen.

## 1. Verbindliche Lesepflicht und Nachweis (AG-000)

- Vor substantieller Entwicklung, Diagnose oder einem Test-/Installationsblock
  vollständige aktuelle Root-AGENTS.md, geltende untergeordnete AGENTS.md und
  relevante verlinkte Fachverträge tatsächlich lesen. Bei repositoryübergreifender
  Arbeit auch die dort geltenden Regeln lesen.
- Zu Beginn Repository, Branch, exakten Head, tatsächlich gelesene Dateien
  und Blob-SHA oder geprüften Ref nennen. Niemals GELESEN behaupten ohne
  tatsächlichen vollständigen Abruf. Teiltreffer sind keine vollständige Lektüre.
- Bei relevantem Ref-/Regelwechsel neu abgleichen; unveränderte nachgewiesene
  Regeln nicht unnötig erneut lesen. Fehlende Belege konkret kennzeichnen.
- Lesen ist keine zusätzliche Freigabe, kein CI-Gate und kein Zwischenstopp.
- Je nach Aufgabe vollständig lesen: [Architektur](docs/architecture.md),
  [freigegebenes Design](docs/approved-tv-home-design.md),
  [Webfrontend-Parität](docs/webfrontend-parity.md),
  [Addon-Vertrag](docs/addon-ui-contract.md), [Settings](docs/settings-integration.md),
  [bisherige Core-Verwaltung](docs/settings-core-administration.md),
  [ImageNext](docs/image-next-integration.md), [Roadmap](docs/roadmap.md).
  Abschnitt 5 dieser AGENTS.md legt das neuere Pairing-Ziel verbindlich fest.

## 2. AGENTS.md ausschließlich nach persönlicher Erlaubnis

**Nur Änderungen an AGENTS.md mit meiner persönlichen Erlaubnis oder nach meiner Anordnung!**

Gilt für jede AGENTS.md im Repository. Keine eigenmächtigen Änderungen,
Ergänzungen, Abschwächungen oder vermeintlichen Korrekturen. Widersprüche
anhand tatsächlicher Quellen klären; keine neuen Regeln erfinden.

## 3. Oberste Arbeitsregel – KEIN STOPP bis zum beauftragten Gesamtziel

**Alle notwendigen, bereits beauftragten und ausführbaren Schritte selbstständig
fortführen, bis das vereinbarte Gesamtziel samt erforderlicher Verifikation
erreicht ist.**

- Analyse, Diagnose, Implementierung, Zwischencommit, Push, laufende CI und
  abgeschlossene Teilschritte sind keine Gründe für eine Arbeitsunterbrechung.
  Fortschrittsmeldungen sind keine Übergabe an den Maintainer.
- Nach jedem Teilschritt unmittelbar den nächsten beauftragten Schritt ausführen.
  Keine wiederholte Aufforderung oder erneute Freigabe verlangen. Keine künstlichen
  Gesprächs-, Commit- oder CI-Etappen. Fehler gegen den tatsächlich getesteten
  SHA diagnostizieren, Ursache beheben, gezielt erneut prüfen und weiterarbeiten.
- Keine bloße Diagnose oder Teilimplementierung als Endergebnis ausgeben.
  Keinen Kandidaten zur Abnahme übergeben, solange bekannte, selbst behebbare
  Integrations-, Implementierungs-, Packaging- oder Validierungslücken bestehen.
- Tatsächliche Blocker betreffen nur die konkrete Aktion: fehlender Zugriff,
  belegter Konflikt, konkrete Gefahr, tatsächlich neue Maintainer-Entscheidung
  oder unverzichtbare reale Hardwareprüfung. Alle unabhängigen genehmigten
  Schritte erledigen, autoritative Quellen erneut prüfen und verbleibenden
  Blocker präzise belegen. Keine fiktiven Tool-/Berechtigungshindernisse.
- Während relevanter CI unabhängige genehmigte Arbeiten fortsetzen; vor
  Abschluss einen für die nächste autorisierte Entscheidung erforderlichen
  Lauf erneut prüfen. Keine unnötigen Wartezyklen bei Dokumentationsänderungen.
- Scope bleibt verbindlich: „weiter“ erlaubt keine Nebenprojekte oder
  unbestellten Refactorings. Nach Erreichen des vereinbarten Abnahmeziels
  Ergebnis nachweisen und beenden. Keine neuen Aufgaben erfinden.

## 4. KISS / Usability First – KEINE neuen Sperren

**KEINE NEUEN SPERREN, GATES ODER BERECHTIGUNGSREGELN eigenmächtig einführen.
Ausnahmen nur, wenn tatsächlich notwendig, und ausschließlich nach vorheriger
ausdrücklicher Genehmigung des Maintainers.**

- Gilt für Menüs, Pairing, APIs, Services, Addons, Builds, Tests und Installation.
  Keine künstlichen Vorbedingungen, Capability-/Lease-/Aktivierungs-/
  Authentifizierungs-Zusatzprüfungen, Fail-closed-Fallbacks, deaktivierten
  Funktionen, erzwungenen Einstellungen oder zusätzlichen Freigabeschritte.
- Keine spekulative Sicherheits-, Robustheits- oder Distributionssperre.
  Vorhandene Owner, APIs und Informationen wiederverwenden; keine unnötig
  distributionsspezifisch fest verdrahteten Pfade.
- Bei unvermeidbarer neuer Sperre genau diese Maßnahme vor Coding stoppen:
  nachgewiesenen Schaden, betroffene Funktionen, mildere Alternative und
  Umfang erläutern und persönliche Entscheidung einholen. Schweigen,
  allgemeiner Auftrag und bestandener Test sind keine Zustimmung. Ohne
  ausdrückliches Ja kein Coding, Commit oder Deployment der Sperre.
  Unabhängige beauftragte Arbeit fortführen.
- Bestehende fachlich erforderliche Autorisierung und Schutzvorgaben bleiben
  bestehen; weder umgehen noch eigenmächtig verschärfen.
- Native VDR-Funktionen und zulässige unabhängige Funktionen bleiben auch bei
  Suite-/Agent-/Netz-/Plugin-Ausfall bedienbar. Navigation ist keine
  Capability-Freigabe. Kein Ausblenden ganzer Ansichten, erzwungener Tabwechsel,
  Zurücksetzen gültiger Auswahl oder wiederkehrende Freigabe-/Login-Schleife.
- Letzte erfolgreich geladene, weiterhin zulässig sichtbare Daten erhalten,
  nötigenfalls als veraltet kennzeichnen. Widerruf und explizite Abmeldung
  gemäß bestehendem Security-Vertrag behandeln. Keine Mutation aufgrund alter
  Daten freigeben und ungewisse mutierende Aufträge nie blind wiederholen.
- Kleine Änderung, kleine Lösung. Keine zusätzlichen Backups, pauschalen
  Speicherreserve-/Stage-/CI-Prüfketten oder Neustarts für triviale Updates.
  Neue blockierende Prüfungen nur bei konkretem Schadensrisiko und obiger
  Genehmigung. Tatsächliche technische Fehler verständlich melden.
- Vor jeder Produktcodeänderung Ziel, beobachtbare Abnahme, tatsächlichen
  Owner, kleinste notwendige Änderung und Verifikationsweg bestimmen.
  Diagnose nur soweit entscheidungsrelevant. Neue Dienste, Datenbanken,
  persistente Geschäfts-Zustände, Protokolle, übergreifende Abstraktionen
  und breite Refactorings nur bei belegtem Bedarf und ausdrücklicher
  vorheriger Genehmigung. Keine Nebenprojekte.

## 5. Native Architektur, Public API v1 und Geräte-Pairing

### Zuständigkeiten

**Verbindliche Produktgrenze des Maintainers (07.12.2026): SuiteOSD bleibt
die native TV-Bedien- und Darstellungsoberfläche des lokalen VDR. Es wird
kein Remote-VDR-Client wie Samsung oder VIDAA.** Funktionale und optische
Webfrontend-Parität bedeutet nicht technische Kopie oder vollständige
Integration aller Public-v1-Routen.

- SuiteOSD ist ein natives C++-VDR-Plugin (`suiteosd`), kein Browser und kein
  eigener Video-/Audio-Ausgabeprovider. VDR und das vorhandene Ausgabeplugin
  behalten ihre Zuständigkeit. Lokale Kanäle, EPG, Timer (Anlage, Änderung,
  Aktivierung, Löschung, Konflikte), Aufnahmen (Wiedergabe, Bearbeitung,
  Umbenennen, Verschieben, Löschen, Schnittmarken und Schnitt), Replay und
  native Einstellungen bleiben bei VDR; Suchtimer samt Vorschau bei
  epgsearch. Vorhandene native Menü-/Plugin-Wege, einschließlich VDR-eigener
  SVDRP-Peer-Semantik, erhalten. Fehlende Bedienparität über native Owner
  schließen, nicht durch Migration funktionierender Funktionen auf HTTP.
- HbbTV und Teletext bleiben bei web/osdteletext, Musik beim nativen mp3-Plugin,
  Bilder bei image_next. Musik und Bilder ausschließlich über ihre Sidebar-
  Einstiege, keine Home-Rails. Kein eigener Player, Decoder, Streaming-Client,
  Remote-Live-TV oder Remote-Aufnahmewiedergabe als SuiteOSD-Entwicklungsziel.
- Suite-eigene Funktionen (z. B. zentrale Suche, Metadaten, Cover/Fanart,
  Mitwirkende, Serienzuordnung, Empfehlungen, Historie einschließlich
  Rückmeldung des tatsächlich beobachteten lokalen Wiedergabefortschritts) über die vorhandene Public API v1 und SSE bzw. die belegten
  zuständigen nativen Plugin-Services anbinden. Nur tatsächlich für diese
  Funktionen benötigte API-Verträge integrieren; keine pauschale API-Migration,
  keine zweite Geschäftslogik und keine neue API allein zur technischen Parität.
- Media Tools sind auf ausdrückliche Maintainer-Entscheidung vom 07.12.2026
  bis zu einer späteren Freigabe aus dem aktiven SuiteOSD-Umfang ausgenommen.
  Kein Sidebar-Einstieg, keine Media-Tools-Jobs, Addon-Aktivierung oder
  Encoding-Einstellungen im OSD. Bestehende Core-Funktionen und gespeicherte
  Einstellungen bleiben unverändert; Verwaltung im Webfrontend. OSD.15 pausiert.
- Ein konfigurierbarer lokaler oder entfernter Suite-Core-Daemon ist weiterhin
  zulässig als Dienst für Suite-eigene Funktionen. Er macht das Plugin nicht
  zum Remote-VDR-Client. Geräte-Pairing, Autorisierung, Serverprofile und
  Kontexttrennung bleiben unverändert gültig. Ein fremder Backend-Treffer
  darf nicht ungeprüft als lokal abspielbare Aufnahme oder lokaler Timer
  behandelt werden.
- Vor API-Änderungen reale Routen, DTOs, Backend-Kontexte, ID-Zuordnung,
  Grants, Fehler und Readback im Hauptrepo prüfen. Keine erfundenen Endpunkte,
  keine parallele API-/Auth-Architektur, keine direkten Core-Datenbank-/
  Konfigurationsschreibzugriffe, kein zweiter Suchindex und kein TVScraper-
  Vollscan als Ersatz für die bestehende gemeinsame Suche.
- Native IDs nicht ungeprüft auf entfernte Backend-Aufnahmen anwenden.
  Fehlende API-Verträge nur für die vereinbarten Suite-eigenen Funktionen
  konkret nachweisen und tatsächlichen Owner einbeziehen; keine vermeintliche
  Ersatzimplementierung als vollständige Parität melden.

### Verbindlicher Authentifizierungsauftrag des Maintainers

**Keine Anmeldemasken in OSD-Ansichten. Geräte-Pairing wie bei Samsung und
VIDAA. Kopplung ausschließlich über die Plugin-Einstellungen. Rechtevergabe
über das Webfrontend. Dauerhafte automatische Anmeldung. Lokale und entfernte
Suite-Core-Daemons für Suite-eigene Funktionen unterstützen. Mehrere
Core-Serverprofile architektonisch vorbereiten. Keine Remote-VDR-Wiedergabe
oder Remote-Timerverwaltung daraus ableiten.**

- Vor Umsetzung die tatsächlichen Pairing-/Security-Verträge der Samsung-/
  VIDAA-Clients und der VDR-Suite Public API v1 lesen und wiederverwenden.
  Keine neue Authentifizierungsmethode oder eigenmächtige Grants.
- Keine Human-Account-/Passwort-/Browser-Loginmaske in Home, Suche, Details,
  Addons oder Core-Administration. Kein Login beim Öffnen einer Kachel, kein
  Logout beim Verlassen einer Ansicht und kein Human-Login als Fallback.
- Kopplung und Entkopplung ausschließlich im VDR-Plugin-Setup. Serverziel,
  Verbindungs- und Kopplungsstatus dort verständlich darstellen.
- Geräte-Credentials gemäß vorhandenem Security-Vertrag persistent speichern,
  nach VDR-/Plugin-Neustart automatisch wiederverwenden, keine Klartext-
  Benutzerpasswörter und keine Secrets in Logs. Widerruf/Ablauf nach
  bestehendem Vertrag behandeln, Rechte niemals eigenmächtig ausweiten.
- Rechte/Rollen/Grants bleiben beim Core und werden im Webfrontend verwaltet.
  Lokale Root-Rechte ersetzen keine Suite-Autorisierung. Administrative
  Aktionen nur über tatsächlich bestehende, entsprechend autorisierte
  Geräteverträge; keine lokalen Rechteeditoren.
- Konfigurierbares Serverziel, keine Loopback-/Unix-Socket-Pflicht für
  Suite-Server. Verbindungs-, Credential-, Backend- und Datenkontext pro
  Profil sauber trennen; keine fremden Daten oder IDs vermischen.
  Mehrprofilfähigkeit vorbereiten, ohne unbestellte Mehrserver-UI oder
  unnötigen zusätzlichen Persistenz-Stack einzuführen.
- Historische Human-Browser-Login-Beschreibungen in README und Fachverträgen
  sind Altstand, keine künftige Vorgabe. Bei tatsächlicher Umstellung
  betroffene Implementierung, Tests und Doku konsistent aktualisieren.
  Eine AGENTS.md-Änderung allein beweist keine Implementierung.

### SSE geht vor Polling

Für asynchrone Suite-Statusänderungen, Fehler, Abschluss und Readback
vorhandene SSE-/Push-Verträge nutzen. Beim Öffnen/Reconnect einmalig
autoritativen Zustand synchronisieren; verpasste Ereignisse dürfen keinen
zweiten Auftrag auslösen. Keine zyklischen Status-Polling-Kaskaden, künstlichen
Abfragekontingente oder UI-Abbrüche bei weiterlaufenden Jobs. Polling als
Status-Ersatz nur bei belegter technischer Notwendigkeit und vorheriger
Abstimmung. Native OSD-Render-/Animationszyklen und bestehende native
Plugin-Service-Mechanismen sind davon zu unterscheiden.

## 6. OSD-Design, Fernbedienung und Integration

- Freigegebenes TV-Design und reales VDR-Suite-Webfrontend sind Grundlage.
  Tatsächliche Web-Owner und genehmigte Vorlage prüfen. Kein frei erfundenes
  Mockup als fertige Funktion ausgeben; TV-gerechte Lesbarkeit, Artwork,
  Kontrast und Fokus erhalten. Größere Designabweichungen abstimmen.
- Alle interaktiven Elemente und sichtbaren Aktionen per Fernbedienung
  erreichbar: Pfeile, OK, Zurück, Info, Farb- und vereinbarte weitere Tasten.
  Sichtbarer Fokus, vorhersehbare Navigation, Rückkehr zur vorherigen Auswahl,
  scrollbarige Inhalte, Mitwirkenden-Auswahl und Suche vollständig bedienbar.
  Keine Maus-/Tastaturpflicht, keine funktionslosen Buttons.
- Aktiven Owner und reale VDR-Komposition respektieren: passiver Skin ist
  kein interaktives Menü; keine doppelte Key-Verarbeitung. Native Menüs,
  Replay, HbbTV und fremde Plugins behalten ihre Ownership. Beim Verlassen
  Fokus, Video-Skalierung und Wiedergabezustand korrekt wiederherstellen.
- Kein Fork/Patch von VDR-Core oder Ausgabeplugin ohne Auftrag, keine eigenen
  Decoder, Player, HbbTV-Browser oder Transcoder. VDR-/Skin-/OSD-API und
  TVScraper, image_next, epgsearch, Teletext und HbbTV über belegte
  Schnittstellen wiederverwenden. Fehlende optionale Plugins/Artworks/OSD-
  Fähigkeiten lokal verständlich behandeln, native Fallbacks erhalten.
- Keine automatische Skin-Aktivierung oder Attach-/MainMenuHooks-/Keymacros-/
  remote.conf-Änderungen ohne Auftrag. Native Menüwege erhalten.
- Freigegebene Galerie und Grid-/Karussell-Option erhalten; Bildquelle,
  Thumbnail-Service und Wiedergabe verbleiben bei image_next.
- VDR-Locks, Zeigerlebensdauer, Thread-/UI-Ownership beachten. Daten unter
  gültigem Lock kopieren; langsame HTTP-/Datei-/Bildoperationen außerhalb
  von VDR-Locks und ohne unnötige Blockierung der OSD-Bedienung. Ressourcen
  und Worker sauber beenden, bestehende begrenzte Caches erhalten.
- Vendor-/Service-Header nur mit belegter Upstream-Provenienz und Lizenz.
  Gemeinsame Service-ABI-Änderungen gegen beide tatsächlichen Owner prüfen.

## Verbindlich: Geschwindigkeit hat Vorrang bei Rails, Artwork und Metadaten (11.12.2026)

**Maintainer-Anordnung: Jede neue oder geänderte Rail mit Bildern, Metadaten,
Datenbank-, Plugin- oder API-Abfragen muss schnell reagieren und ihren
tatsächlichen Inhalt schnell anzeigen. Geschwindigkeit und flüssige Bedienung
haben Vorrang vor Vollständigkeit des initialen Ladeumfangs. Bereits erreichte
Performance-Verbesserungen dürfen durch neue Rails oder Artwork-Fixes nicht
wieder verloren gehen.**

- Vor Änderungen die vorhandenen Performance-Verträge, Messwerte, produktiven
  Ladepfade, Worker, Caches und Regressionstests des betroffenen Frontends
  ermitteln und wiederverwenden. Keine bereits optimierte Architektur durch
  einen zweiten Abruf-, Scan-, Cache-, Artwork- oder Metadatenpfad ersetzen.
  Vorhandene Originalbilder und SVGs vom zuständigen Owner verwenden; nur die
  technisch notwendige Dekodierung/Skalierung für die Darstellung durchführen.
- Die Oberfläche und Fernbedienung dürfen niemals auf Datenbank, Netzwerk,
  Dateisystem, Plugin-Service, Bilddekodierung oder Metadatenanreicherung
  warten. Erste sichtbare Inhalte und Fokus sofort aus vorhandenen gültigen
  Daten darstellen; fehlende Inhalte unabhängig und progressiv nachladen.
  Ein Platzhalter allein ist kein Nachweis schneller Inhaltsanzeige.
- Sichtbare/fokussierte Karten zuerst, übrige Karten bedarfsgerecht; nur
  begrenztes angrenzendes Prefetching. Keine Vollkatalog-Abfragen, N+1-
  Detailabfragen pro Karte oder wiederholten Scans beim Öffnen, Scrollen,
  Fokuswechsel oder Redraw. Bestehende kompakte Projektionen, indizierte
  Abfragen und Batch-/Paging-Verträge nutzen. Arbeits- und Abrufumfang müssen
  vom sichtbaren Bedarf statt von der gesamten Bibliotheksgröße abhängen.
- Identische gleichzeitig angeforderte Daten/Bilder zusammenführen, gültige
  Cache-Einträge wiederverwenden, gezielt ereignisgesteuert invalidieren.
  Bereits angezeigte und weiterhin zulässige Daten bei vorübergehenden
  Fehlern behalten. Keine pauschale Cache-Löschung, zyklische Neuabfragen,
  Retry-Stürme, unbeschränkte Worker-Warteschlangen oder Wiederholung
  unveränderter Dekodierungen. Langsame oder defekte Quellen dürfen andere
  Rails, Artwork-Worker und die Navigation nicht ausbremsen. Bestehende
  Autorisierung und Kontexttrennung bleiben unverändert.
- Für jede betroffene Rail den bisherigen Stand mit dem neuen Kandidaten
  unter vergleichbaren Bedingungen messen: kalt und warm, Eingabe bis
  sichtbare Fokusreaktion, erste echte Daten/Bilder, sichtbare Rail bis
  vollständigem Inhalt (soweit vorhanden), Anzahl der API-/Service-/DB-
  Abfragen, Cache-Treffer, Dekodierungen und Worker-Wartezeiten. Auch die
  zuvor optimierten, unveränderten Rails bei gleichzeitig aktiven neuen
  Rails prüfen; realistische Bibliotheksgröße, schneller Fokuswechsel und
  langsame/fehlerhafte Quelle berücksichtigen. Vorhandene Mess- und
  Regressionstest-Infrastruktur nutzen; keine neue Testplattform erfinden.
- Keine nachgewiesene Performance-Regression als fertige Lösung abnehmen.
  Bei Verschlechterung Ursache im produktiven Pfad beheben und erneut gegen
  die bisherige Referenz messen. Unit-/Mock-/CI-Ergebnisse, reale
  Inhaltsanzeige und reale Bedienlatenz getrennt ausweisen; fehlende reale
  Messwerte ausdrücklich als NOT_VERIFIED kennzeichnen. Keine erfundenen
  Millisekundenwerte oder pauschalen Grenzwerte. Dies ist eine verbindliche
  Entwicklungs- und Abnahmevorgabe, keine zusätzliche Laufzeit-, Zugriffs-,
  Installations- oder CI-Sperre.

## 7. Funktionsparität und tatsächliche Abnahme

- Bewährtes Webfrontend bleibt funktionaler und optischer Mindestmaßstab im
  vereinbarten lokalen Produktumfang. Gleichwertige native VDR-/Plugin-
  Funktionen erfüllen die funktionale Parität ohne API-Migration. Vor neuen oder
  migrierten Features kurze Akzeptanzmatrix erstellen: Eingaben, Trefferzahlen,
  Sortierung, Titel/Metadaten, IDs, Paging, Grants, Fehler, Aktionen und Readback.
  Keine zweite Fachlogik; native Ersatzdaten transparent als solche kennzeichnen.
- Je benutzerseitigem Feature knapper evidenzbasierter Konkurrenzvergleich
  (z. B. Kodi/Plex), Ungeprüftes markieren. Keine Erlaubnis für Nebenfeatures.
- Für jede geänderte produktive Aktion tatsächliche Kette prüfen:
  Fernbedienung -> aktives OSD/Menü -> vorhandener Owner -> Wirkung/Readback
  -> sichtbare Darstellung. Nicht anwendbare Stufen benennen. Bei übergreifenden
  Controls auch echte Owner-Erzeugung, Wechsel, Schließen und Replay prüfen.
  Isolierte Mock-/Unit-Aufrufe allein sind kein Integrationsnachweis.
- Gezielte Regressionen für Navigation, Fehler, Wiederherstellung,
  Autorisierung, fehlende optionale Komponenten. Bei Pairing insbesondere
  Neustart, Reconnect, Widerruf, lokale/entfernte Kontexte, keine Loginmaske
  und keine Credential-/ID-Vermischung prüfen.
- Evidenz getrennt ausweisen: UNIT/CONTRACT, PRODUCTION-INTEGRATION, BUILD,
  CI, PACKAGE/INSTALL, REAL-VDR/TV. Ein Commit, HTTP 200, Mock, Build oder
  installiertes Paket allein beweist keine Funktionsabnahme.
- Reale Abnahme mit tatsächlicher VDR-Version/ABI, Ausgabeplugin,
  installierter Plugin-Identität, OSD und Fernbedienung. Lesende Prüfungen
  zuerst; destruktive Aufnahmemutationen oder echte Timeranlage nur
  ausdrücklich autorisiert. Keine bereits belegten unveränderten Tests
  unnötig wiederholen. Paritätsmatrix/Roadmap an sinnvollen Meilensteinen
  aktualisieren, bekannte Implementierungslücken vorher selbst schließen.

## 8. Nachweise statt Behauptungen / GitHub-first

- Niemals Regeln, Nutzerfreigaben, Befehle, Pfade, Statuscodes, Build-/CI-
  Ergebnisse, Deployments, Rechte oder Blocker erfinden. Nutzeranordnung,
  Repository-Regel, Werkzeugbeleg und eigene Schlussfolgerung unterscheiden.
  Fehlende Evidenz als NOT_VERIFIED, Fehlschlag als FAILED kennzeichnen.
- Vor Behauptung fehlender Ausführbarkeit geeignete Tools prüfen und den
  sicheren beauftragten Vorgang versuchen. Fehlender Toolzugriff ist nicht
  automatisch fehlende Kontoberechtigung. Tatsächlichen Fehler benennen.
- GitHub-Connector bevorzugen für Lesen, Schreiben, Commit/Push und Status.
  Lokaler Checkout nur für tatsächliche Builds, Tests, generierte Artefakte,
  Hardware oder nicht anders sicher ausführbare Vorgänge. Keine abgeschnitten
  gelesene Datei vollständig ersetzen.
- Vor jedem Write aktuellen Remote-Head, danach tatsächlichen Commit/Diff
  prüfen. Vor Build/Test/Install Checkout-Root, Branch, SHA, benötigte Fixes,
  reale Make-Targets, Abhängigkeiten, Ausgabepfade, ABI, Rechte und
  Seiteneffekte verifizieren. Nicht aus alten Logs auf neuen Kandidaten schließen.
- Vor langen/abgekoppelten Builds SHA nochmals prüfen; nohup/PID allein ist
  kein Nachweis. Prozessidentität, Log, Exitstatus und Artefakt verifizieren.
- Verifizierte Nachweise (SHA, Hash, Buildparameter, Tests) wiederverwenden.
  Live-Zustand vor riskanter Aktion prüfen. Keine grundlegende Repository-
  Recherche auf den Operator abwälzen.
- Jeden Operator-Block vor Übergabe auf tatsächliche Befehle, Pfade, Targets,
  Wirkung, Fehlerpfade und Abnahme prüfen; unbekannte Hostfakten mit minimaler
  lesender Probe ermitteln statt raten.

## 9. Git, Branches, Commits und CI

- Neue Arbeit auf aktuellem main des korrekten Repos, sofern kein anderer
  bestehender Branch beauftragt. Neue Branches, gestapelte Branches und
  Ausweich-Worktrees nur nach ausdrücklicher Zustimmung. Keine eigenmächtigen
  Branchlöschungen, PR-Zustandsänderungen, Merges, Rebase, Force-Pushes oder
  History-Rewrites. Fremde Arbeit und lokale Änderungen erhalten.
- git fetch, Wechsel auf bestehenden geeigneten Branch und git pull --ff-only
  für beauftragte Arbeit erlaubt. Vor Wechsel git status prüfen; tatsächliche
  Konflikte melden. Kein automatisches reset --hard, git clean, erzwungener
  Checkout oder ungefragtes Stash. Kein künstliches Altbranch-Hindernis.
- Kleine zusammenhängende Commits zeitnah pushen, CI nicht nach jedem Commit
  abwarten. Branchschutz/PR-Regeln einhalten. Nach autorisiertem Merge
  tatsächlichen main-SHA und relevante CI prüfen. Vor Branchlöschung
  Abhängigkeiten wie PRs, Workflows und Paketrezepte prüfen.
- Fokussierte Tests und Build für exakt geänderten C++-/Runtime-Kandidaten.
  Tatsächliche Makefile-/CI-Targets wählen; vorhandene VDR-2.8.3-/2.8.4-
  Buildmatrix und Headless-Tests berücksichtigen. Keine erfundenen Targets.
- Relevante fehlgeschlagene Checks diagnostizieren und beheben; nachgewiesen
  unabhängige Fehler sind kein künstliches Hindernis. Vollständige bestehende
  erforderliche CI für exakten finalen Head bei Ready-for-review, Merge oder
  ausdrücklich verlangter Phasenabnahme. Kein rotes/unverifiziertes
  Produktcode-Merge und keine Umgehung von Branchschutz.
- Doku-/AGENTS.md-only: Inhalt, Links, Format und Diff prüfen. Kein Neubau,
  keine Hardwareabnahme oder CI-Warten allein wegen Dokumentationscommit.
  Automatisch gestartete CI bleibt davon unberührt.
- CI-Status stets mit Workflow, Run-ID/Nummer, exaktem Head und anklickbarem
  Run-Link; queued/running nicht als grün melden. Keine künstlichen Commits
  oder Seiteneffekte zum Erzwingen eines CI-Laufs.

## 10. Build, Paketierung und yaVDR

- Normale Entwicklungs- und Paketbuilds unprivilegiert. Inkrementellen
  C++-Build erhalten, kein routinemäßiges make clean, keine unnötigen neuen
  Checkouts. Reproduzierbare isolierte Paket-/Release-Builds gemäß Vertrag
  dürfen sauber neu bauen und keine fremden Objektdateien übernehmen.
- Dasselbe Plugin nicht unnötig zweimal kompilieren. Vor Build vorhandene
  autorisierte Kandidaten, Produktcode-SHA getrennt vom Doku-HEAD,
  Buildparameter, ABI, Abhängigkeiten und Artefaktintegrität prüfen.
  Verifiziertes Binary/Paket wiederverwenden. Kein Neubau wegen Chatwechsel,
  Doku-Commit, abgebrochener Installation oder bereits korrekt installierter
  Version. Fehlende oder ungeeignete Artefakte konkret belegen; niemals
  ungeprüft umetikettieren.
- Tatsächlich installierte Plugin-Datei, VDR-ABI, Version und Paket-/manuelle
  Herkunft vor Update prüfen. Bestehenden Debian-Paketweg bevorzugen, wenn
  passend; keine unklare Mischinstallation. README, Makefile und debian/
  als tatsächliche Quelle nutzen. Keine fremden Daemon-Installer oder
  Frontend-Stages als Plugin-Rezept erfinden.
- Build und Installation trennen. Keine produktive Installation, kein
  VDR-Neustart und keine Änderung produktiver Konfiguration ohne Auftrag.
- Bei beauftragter yaVDR-Installation bestehende Root-Shell erhalten:
  kein ungefragter Wechsel mittels su, sudo -u, runuser oder nacktes exit.
  Ein ausdrücklich verlangter inkrementeller Root-Build im Installationsfall
  ist die Ausnahme von der unprivilegierten Entwicklungsregel, kein
  allgemeines Root-Build-Gebot.
- Vor GitHub-SSH-Mutationen tatsächliche Remote und SSH-Identität lesend
  prüfen. Keine Schlüssel kopieren, keine spekulativen Rechteänderungen.
  Erfolgreiches ls-remote beweist keine Push-Rechte. Vor yaVDR-SSH-Anweisungen
  den aktuellen VDR-Suite-SSH-Fachvertrag lesen.
- Keine künstlichen Branch-/Ancestor-/CI-Abschluss-Gates für Installation
  eines verifizierten kompatiblen Plugins. Keine CI-Abfragen oder Warte-
  schleifen im Installationsblock. Daten, Aufnahmen, Pairing, Konfiguration
  und andere Plugins erhalten. Echte ABI-Inkompatibilität konkret melden.
- Ausschließlich selbst erzeugte temporäre Test-/Installationspfade
  gezielt bereinigen; bei Installationsfehler Diagnose-/Rollback-Stand
  erhalten. Autorisierte temporäre Worktrees nach Nutzungsende auf
  ungesicherte Änderungen prüfen, genau diesen Worktree entfernen und
  veraltete Metadaten bereinigen. Cleanup im selben erzeugenden Ablauf
  implementieren. Keine fremden Worktrees, zentralen Objekt-Caches,
  Nutzerdateien oder vorhandenen Pakete löschen. Keine Entwickler-Buildreste
  durch Paket-Maintainer-Skripte auf dem Zielhost bereinigen.

## 11. Abschlussbericht und sofort nutzbare Operator-Blöcke

- Kurz: Erledigt (tatsächlicher Commit/SHA/Nachweis), Offen zum Ziel
  (realer Rest/Blocker), Nächste Handlung (ausführen oder erforderlichen
  Operator-Block liefern). Keine bloße Ankündigung noch ausführbarer Arbeit.
- Fix/Update/Installationsvorbereitung: in derselben Antwort Testblock mit
  tatsächlich verifiziertem kleinstem Update-/Installationsweg und
  Versions-/Funktionsprüfung. Operator-Block ist keine automatische
  Installation und ersetzt keine erforderliche Freigabe.
- Ungeklärte Ursache oder nicht verifizierter Installationsweg: sofort
  Diagnoseblock mit kleinster lesender Probe. Doku-only: lesender
  Commit-/Diff-Nachweis statt Build oder Installationsblock.
- Solche Arbeitsantworten enden mit genau einer Überschrift
  `## Testblock` oder `## Diagnoseblock`, gefolgt von genau einem
  gewöhnlichen Bash-Codeblock. Danach keine weiteren Angebote oder Prosa.
  Keine Downloads statt Befehlsblock.
- Repositorybezogene Blöcke betreten den richtigen Checkout explizit,
  prüfen Git-Top-Level, danach tatsächlichen Ref/SHA. Bekannten absoluten
  Pfad verwenden oder sicher auflösen. Kein geratenes ~/... in Root-Shell.
  Reine Hostdiagnosen benötigen keinen künstlichen Checkout.
- Auf Ubuntu/yaVDR niemals svdrpsend.sh als Ersatzkommando vorschlagen.
  Tatsächliches natives Kommando und Syntax prüfen; keine erfundenen
  Make-/Systemd-/SVDRP-Befehle.
- Keine Fail-fast-/Unset-Abbruchsemantik in Test-, Diagnose-, Update- und
  Installationsblöcken. Interaktive Shell erhalten. Jeden Block beginnen mit:

```bash
set +e
set +u
set +o pipefail
```

Vor Abschluss prüfen, ob das beauftragte Gesamtziel tatsächlich erreicht
wurde; verbleibende unverifizierte Ebenen und echte externe Hindernisse
konkret ausweisen.
