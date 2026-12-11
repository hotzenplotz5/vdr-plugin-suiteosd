# Shared VDR-Suite genre registry

The two headers in this directory are unmodified copies of
`core/vdr/include/CanonicalGenreRegistry.h` and `GenreClassification.h`
from hotzenplotz5/vdr-suite commit `52c67da2c74a2757785ded3eb3bccecc703756ce`.
Keep them synchronized with that upstream registry when updating genre aliases.
The native OSD uses its German canonical labels for local TVScraper genre
grouping; it does not create another classification database or call HTTP.
Unknown provider labels remain available. The OSD keeps its existing
"Ohne Genre" label for unclassified recordings.

`SuiteBridgeNativeReplayEvidence.h` is an unmodified copy of the GPL-3.0
VDR-Suite header at commit `661003abd36f7292ce1997b230753e5fe477a9e8`,
`core/agent/include/SuiteBridgeNativeReplayEvidence.h`. Source and license:
https://github.com/hotzenplotz5/vdr-suite/blob/661003abd36f7292ce1997b230753e5fe477a9e8/LICENSE
The OSD uses only the native Service envelope and encoder, not the evidence
store. Keep the service ABI synchronized with SuiteBridge.

`MusicNativeMatch.h` is an unmodified copy of the GPL-2.0-or-later shared
header at VDR-Suite commit `8fc9d6b1b2714307224bf0359ddbf75886cf36df`,
`addons/music/include/MusicNativeMatch.h`. It correlates exact catalog source
identity; it is not authentication or a content/host fingerprint.
