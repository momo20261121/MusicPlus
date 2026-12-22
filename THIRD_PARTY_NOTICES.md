# Licensing and attribution

## Original CardputerZero Music application

Music+ builds on [CardputerZero Music](https://github.com/CardputerZero/Music),
from upstream revision
[`b4ad7cb`](https://github.com/CardputerZero/Music/commit/b4ad7cb6c77ad570e043b2e2126439f9a6bec071).
Copyright in the original application belongs to its respective authors.
The upstream repository has no explicit project license at the time of release
preparation. The [MIT License](LICENSE) covers original Music+ contributions
whose copyright holders have authorized that license. Redistribution of the
inherited source or combined executable requires an applicable legal basis,
such as permission from the rights holders or a compatible license. Preserve
existing upstream copyright and licensing notices.

Music+ uses the following external libraries and assets. These components retain
their own applicable licenses and copyright notices.

## Code dependencies

The version references are taken from the source project's `repos.json`.

| Component | Version | License and upstream material |
| --- | --- | --- |
| LVGL | 9.5.0 | [MIT](https://github.com/lvgl/lvgl/blob/v9.5.0/LICENCE.txt) and [embedded component notices](https://github.com/lvgl/lvgl/blob/v9.5.0/COPYRIGHTS.md) |
| Smooth UI Toolkit | 2.13.0 | [MIT](https://github.com/Forairaaaaa/smooth_ui_toolkit/blob/v2.13.0/LICENSE) |
| libjpeg-turbo | 3.0.4 | [IJG and BSD-style terms](https://github.com/libjpeg-turbo/libjpeg-turbo/blob/3.0.4/LICENSE.md) |
| spdlog | 1.17.0 | [MIT](https://github.com/gabime/spdlog/blob/v1.17.0/LICENSE) |
| fmt | included with spdlog | [MIT](https://github.com/gabime/spdlog/blob/v1.17.0/include/spdlog/fmt/bundled/fmt.license.rst) |
| miniaudio | 0.11.25 | [Unlicense or MIT-0](https://github.com/mackron/miniaudio/blob/0.11.25/LICENSE) |
| stb_vorbis | included with miniaudio | [MIT or Unlicense](https://github.com/mackron/miniaudio/blob/0.11.25/extras/stb_vorbis.c) |
| TagLib | 2.0.2 | [LGPL 2.1](https://github.com/taglib/taglib/blob/v2.0.2/COPYING.LGPL) or [MPL 1.1](https://github.com/taglib/taglib/blob/v2.0.2/COPYING.MPL), per upstream file notices |
| utfcpp | included with TagLib | [Boost Software License 1.0](https://github.com/nemtrif/utfcpp/blob/df857efc5bbc2aa84012d865f7d7e9cccdc08562/LICENSE) |
| SQLiteCpp | 3.3.3 | [MIT](https://github.com/SRombauts/SQLiteCpp/blob/3.3.3/LICENSE.txt) |
| SQLite | included with SQLiteCpp | [Public domain](https://sqlite.org/copyright.html) |

The application uses system libraries including zlib, SDL2 (desktop) and
PulseAudio (device). Their licenses and those of transitive and bundled
components apply as appropriate. The full license files and notices in the
corresponding dependency releases are authoritative.

## Fonts and Unicode

- Noto Sans SC SemiBold and Noto Sans JP SemiBold are distributed under the
  [SIL Open Font License 1.1](https://openfontlicense.org/).
- The text-folding table is generated from Python's `unicodedata` Unicode data.
  See [Unicode data and software licensing](https://www.unicode.org/license.txt).

## Example music

- **Maple Leaf Rag** by Scott Joplin is synthesized from a public-domain Mutopia
  MIDI.
- **Clair de Lune** by Claude Debussy and **Liebesträume No. 3** by Franz Liszt
  are synthesized from MIDI arrangements by Bernd Krueger, distributed under
  [CC BY-SA 3.0 DE](https://creativecommons.org/licenses/by-sa/3.0/de/deed.en).
- The piano tracks were rendered using FluidSynth and MuseScore General Lite,
  with public-domain Splendid Grand piano samples.
- **Daisy Bell (Bicycle Built for Two)** has words and music by Harry Dacre
  (1892). The example recording was performed by the IBM 7094 at Bell Telephone
  Laboratories (1961), with vocal synthesis by John L. Kelly Jr. and Carol
  Lockbaum and accompaniment by Max V. Mathews. The existing source record
  identifies the performers but does not specify a recording redistribution
  license.

Full source information, licenses and checksums are recorded in
`assets/examples/SOURCES.txt`, which is also included with the installed example
music.

## Release notices

Before distributing the complete application, establish the inherited code's
redistribution rights and confirm the licensing of artwork, recordings and font
files. Include the required license texts, copyright notices and any source or
relinking materials for the particular dependency build used.
