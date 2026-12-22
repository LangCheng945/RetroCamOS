# UI language

Settings → Lang toggles English and Traditional Chinese (Taiwan). The app saves
`en` or `zh-TW` under the selected data directory, in `ui-language`. An absent
or unrecognized preference defaults to English. No system locale is changed.

The default build does **not** include a CJK font and continues showing English
even if zh-TW is saved. To test zh-TW, supply a licensed, LVGL 9 compatible C
font exporting `retrocam_zh_tw_14` via CMake
`-DRETROCAM_ZH_TW_FONT_SOURCE=/absolute/path/font.c`. Include the Chinese
characters in the `char32_t` coverage list in `src/main.cpp`. At startup the app
rejects absent/placeholder glyphs and oversized font metrics.
Menu labels and common controls are translated; POST, dynamic diagnostics,
algorithm names, and technical status are not. A 480×320 inspection of each page
with the chosen font on SDL and the Pi panel is still required before shipping.

For a smoke test, launch the simulator on a fresh data directory, open Settings
and tap Lang, then stop and relaunch with the same directory. Confirm persistence
and repeat on a build without the CJK font to verify the English fallback.
