NP.3b – 24.12.2026
===================
Core: work/public-metadata-artwork, alter Patch gegen 180843b24 bereits lokal angewendet.
SuiteOSD: work/mediaplayer-library, vorheriger Core-Roadmap-Patch bereits lokal angewendet.

1. ZIP auf yaVDR in ein eigenes Verzeichnis entpacken; dort:
   bash np3b-apply-test.sh
   Testblock installiert nichts. Er bricht bei Fehlern ab, prüft die tatsächlichen
   Patch-Inhalte per Git-Blob und erstellt nach Tests einen rein lokalen Core-Commit
   der NP.3b-Dateien (keine anderen Änderungen, kein Push/Merge). Dies ist für den
   vorhandenen SHA-gebundenen daemon-only Installer erforderlich.
   Der bereits gebaute unversionierte Daemon ist nicht mit dessen SHA-Siegel
   kompatibel. Der Installer verwendet den vorhandenen Objektcache; er baut einmal
   den installierbaren, versionierten Kandidaten. Der Testblock schreibt erst am
   Ende test-passed.env. Diese Datei darf nicht von Hand erstellt werden.

2. Nach erfolgreichem Testblock in derselben Umgebung:
   bash np3b-install.sh
   Der offizielle Core-Installer prüft Schema-/Quellstand, sichert den alten
   Daemon und installiert nur den Daemon. Bei nicht eindeutigem Live-Stand oder
   DB_REVIEW_REQUIRED bleibt die Installation aus; keine ungeprüfte DB-Migration.
   SuiteOSD: bei Paketbesitz echter Debian-Paketweg, bei manuellem Ursprung
   Austausch des tatsächlich geladenen Plugins. Vor der Installation wird
   der Vorgänger gesichert; bei einem Paket muss ein bytegleiches Rückrollpaket
   vorhanden oder via dpkg-repack erstellbar sein. Kein Apt-Upgrade.
   SVDRP-Timer-Abfrage vor Core-Update und direkt vor VDR-Stopp; aktive und
   innerhalb von 300 Sekunden beginnende Aufnahmen verhindern den Neustart.
   Kein garantierter Schutz bei gleichzeitig manuell gestarteten neuen Timern
   zwischen letzter Abfrage und Stopp: während der Installation keine Timer
   ändern oder Sofortaufnahmen starten. Bei begonnener Aufnahme während
   eines fehlgeschlagenen Neustarts wird OSD-Rollback zurückgestellt.
   Backup-Verzeichnis und Ergebnis bleiben erhalten.
   Keine Datenbankkopie ohne den vom offiziellen Installer geforderten
   getrennten Review; NP.3b enthält keine Schemaänderungen.

3. Danach:
   NP3B_DIAG_SECONDS=90 bash np3b-diagnose.sh
   Während der Aufzeichnung am TV die aufgeführten Ansichten öffnen und
   wiederholen. Keine automatische Löschung/Wiedergabe. Die Auswertung
   zählt tatsächlich beobachtete HTTP-Routen, Proof- und Fallback-Worker,
   Frames, Laufzeiten und RSS. Keine Messung physischer HDMI-Latenz.
   Die Regression im HTTP-Mock ist die strikte Prüfung auf unerwartete
   N+1-Detail-GETs; die Live-Diagnose ist ergänzende Stichprobe.

Tatsächlich lokal geprüft:
- beide Patches vorwärts (Basis) und rückwärts (Kandidat): PASS
- Core-Warnkorrektur: 6 Schleifen genau wie im yaVDR-Compilerlog
- make check-recording-browser: PASS
- tests/video-browser.cpp: PASS mit leerem temporärem Medienverzeichnis
  (erster Aufruf ohne erforderliches Argument war fehlgeschlagen; korrigiert)
- HTTP-Testquellsyntax (g++ -fsyntax-only): PASS
- make check-core-admin-http: BLOCKED (json-c headers/dev/pkg-config fehlen).
  Vollständiger HTTP-Test, Core-Neutests, vollständiger Plugin-Build,
  Installation und Live-TV/Performance müssen auf yaVDR erfolgen.
- bash -n für alle Skripte und drei lokale Aufnahmeschutz-Fixtures: PASS.
  Kein Zugriff auf produktives yaVDR in diesem Arbeitslauf.
