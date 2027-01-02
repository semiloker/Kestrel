# Translating Kestrel

Search for a language in Settings by its native name, English name or code.
The `auto` choice follows Windows display languages in priority order.
English (`en`) is the fallback. Shipped translations are embedded in the EXE.

| Code | Language |
| --- | --- |
| `de` | Deutsch |
| `es` | Español |
| `fr` | Français |
| `it` | Italiano |
| `ja` | 日本語 |
| `ko` | 한국어 |
| `pl` | Polski |
| `pt-BR` | Português (Brasil) |
| `ru` | Русский |
| `tr` | Türkçe |
| `uk` | Українська |
| `zh` | 简体中文 |

## Try a translation locally

1. Copy [example.lang](example.lang) to a new file such as `nl.lang`. Use
   a short code made of ASCII letters, numbers, hyphens and underscores.
2. Translate the values after the first equals sign. Save as UTF-8, one key
   per line. Keep `\n` for a line break and `\\` for a literal backslash.
   Preserve format conversions such as `%ls`, `%.1f`, `%u` and `%%` in order.
   Leave the short tags shown on the HUD intact.
3. Place the file beside the EXE or in `%APPDATA%\Kestrel`. Reopen the
   language picker and select its code. Custom files may be up to 512 KiB.
   Missing keys fall back to English. For a partial override of a built-in
   pack, use its exact filename in the data directory. Built-in files beside
   the EXE are ignored so older ZIPs cannot shadow a newer translation.

## Contribute a built-in pack

Add the completed file here and append an entry with a unique numeric ID,
language code, native name and relative path to
[the registry](../include/languages.def). Add a regional mapping to
`i18n_bi::matchLocale` if needed. Update the table above. Run
`python tools/check_languages.py` from the repository root, then rebuild and
run the test suite. Check the narrow layout, long labels and any new script
on Windows. CJK text uses installed Windows fonts.
