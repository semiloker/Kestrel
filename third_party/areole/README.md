# Areole 0.10.1

This directory contains the software rasterizer, TrueType and CFF readers,
UTF-8 text and glyph cache, and their C89 dependencies from
[semiloker/areole at efd1962](https://github.com/semiloker/areole/tree/efd19625ec8e196b2bd297de99f5c8cc039a3f86).
The source files are unchanged. The upstream MIT license is in LICENSE.
The fallback ASCII bitmaps in ar_font_data.c are derived from Daniel Hepper's
public domain font8x8. See [upstream credits](https://github.com/semiloker/areole/blob/efd19625ec8e196b2bd297de99f5c8cc039a3f86/THIRDPARTY.md).

Kestrel uses the surface, text and path APIs directly, including the internal
headers from this revision. Update the C files and matching headers together.
Windows provides the fonts at runtime. No font files are redistributed.
