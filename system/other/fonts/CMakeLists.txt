# System fonts (docs/font-system-audit-2026-12-04.md, sections 4 and 5)
#
# - The user interface: Inter (System/Regular, Bold, Window, ToolWindow) and
#   JetBrains Mono (System/Fixed), as os/gui/fontdefaults.h names them.
# - Serif: Noto Serif.
# - Fallback: DejaVu (wide Latin, Greek, Cyrillic, symbols, box drawing), then
#   Noto Sans.
# - Documents: Liberation, metric-compatible with Arial, Times New Roman and
#   Courier New (Webster, and fontconfig's 30-metric-aliases.conf).
# - base/: the URW base-35 clones, Syllable Console and Dingbats; lcd/LCD2
#   (the release's LCD-Fonts package; Icni's score display asks for "LCD2"
#   "Normal").
#
# All are static TTFs: the old FontServer opens face 0 of each file only, and
# scans /system/fonts without its subdirectories, so every font is installed
# flat into /system/fonts.  The licences go to /system/fonts/licences (the SIL
# OFL must travel with the fonts).  Bitstream Vera (DejaVu has its shapes) and
# Luxi (its licence forbids changes) are no longer shipped.
file(GLOB BASE_FONTS ${CMAKE_CURRENT_SOURCE_DIR}/base/*)
install(FILES ${BASE_FONTS} lcd/LCD2-Normal.ttf DESTINATION system/fonts)

# _font_download(NAME URL SHA256): a font release, unpacked in
# ports/NAME/src/NAME (its SOURCE_DIR)
function(_font_download name url sha256)
  ExternalProject_Add(font_${name}
    PREFIX ${CMAKE_BINARY_DIR}/ports/font_${name}
    URL ${url}
    URL_HASH SHA256=${sha256}
    DOWNLOAD_DIR ${CMAKE_BINARY_DIR}/downloads
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    CONFIGURE_COMMAND "" BUILD_COMMAND "" INSTALL_COMMAND "")
  if(COMMAND syllable_port_register)
    syllable_port_register(font_${name})
  endif()
endfunction()

# _font_install(NAME LICENCE-FILE FONT-FILE...): install a release's fonts
# (paths in its SOURCE_DIR) into /system/fonts, and its licence as
# /system/fonts/licences/NAME.txt
function(_font_install name licence)
  ExternalProject_Get_Property(font_${name} SOURCE_DIR)
  set(files)
  foreach(f ${ARGN})
    list(APPEND files ${SOURCE_DIR}/${f})
  endforeach()
  install(FILES ${files} DESTINATION system/fonts)
  install(FILES ${SOURCE_DIR}/${licence} DESTINATION system/fonts/licences RENAME ${name}.txt)
endfunction()

# Inter 4.1 (SIL OFL 1.1): the static TTFs in extras/ttf, the weights the UI
# uses (Regular, Medium, SemiBold, Bold) with their italics
_font_download(inter https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
  9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e)
_font_install(inter LICENSE.txt
  extras/ttf/Inter-Regular.ttf extras/ttf/Inter-Italic.ttf
  extras/ttf/Inter-Medium.ttf extras/ttf/Inter-MediumItalic.ttf
  extras/ttf/Inter-SemiBold.ttf extras/ttf/Inter-SemiBoldItalic.ttf
  extras/ttf/Inter-Bold.ttf extras/ttf/Inter-BoldItalic.ttf)

# JetBrains Mono 2.304 (SIL OFL 1.1): the static TTFs with ligatures (the NL
# family, without them, is left out)
_font_download(jetbrains_mono https://github.com/JetBrains/JetBrainsMono/releases/download/v2.304/JetBrainsMono-2.304.zip
  6f6376c6ed2960ea8a963cd7387ec9d76e3f629125bc33d1fdcd7eb7012f7bbf)
_font_install(jetbrains_mono OFL.txt
  fonts/ttf/JetBrainsMono-Regular.ttf fonts/ttf/JetBrainsMono-Italic.ttf
  fonts/ttf/JetBrainsMono-Bold.ttf fonts/ttf/JetBrainsMono-BoldItalic.ttf)

# Noto Sans and Noto Serif 2.015 (SIL OFL 1.1), the hinted TTFs:
# notofonts/latin-greek-cyrillic's releases
_font_download(noto_sans https://github.com/notofonts/latin-greek-cyrillic/releases/download/NotoSans-v2.015/NotoSans-v2.015.zip
  0c34df072a3fa7efbb7cbf34950e1f971a4447cffe365d3a359e2d4089b958f5)
_font_install(noto_sans OFL.txt
  NotoSans/hinted/ttf/NotoSans-Regular.ttf NotoSans/hinted/ttf/NotoSans-Italic.ttf
  NotoSans/hinted/ttf/NotoSans-Bold.ttf NotoSans/hinted/ttf/NotoSans-BoldItalic.ttf)
_font_download(noto_serif https://github.com/notofonts/latin-greek-cyrillic/releases/download/NotoSerif-v2.015/NotoSerif-v2.015.zip
  0e9a43c8a4b94ac76f55069ed1d7385bbcaf6b99527a94deb5619e032b7e76c1)
_font_install(noto_serif OFL.txt
  NotoSerif/hinted/ttf/NotoSerif-Regular.ttf NotoSerif/hinted/ttf/NotoSerif-Italic.ttf
  NotoSerif/hinted/ttf/NotoSerif-Bold.ttf NotoSerif/hinted/ttf/NotoSerif-BoldItalic.ttf)

# DejaVu 2.37 (the final release; Bitstream Vera licence and public domain):
# every face, as before
_font_download(dejavu https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2
  fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7)
ExternalProject_Get_Property(font_dejavu SOURCE_DIR)
install(DIRECTORY ${SOURCE_DIR}/ttf/ DESTINATION system/fonts FILES_MATCHING PATTERN "*.ttf")
install(FILES ${SOURCE_DIR}/LICENSE DESTINATION system/fonts/licences RENAME dejavu.txt)

# Liberation 2.1.5 (SIL OFL 1.1)
_font_download(liberation https://github.com/liberationfonts/liberation-fonts/files/7261482/liberation-fonts-ttf-2.1.5.tar.gz
  7191c669bf38899f73a2094ed00f7b800553364f90e2637010a69c0e268f25d0)
ExternalProject_Get_Property(font_liberation SOURCE_DIR)
install(DIRECTORY ${SOURCE_DIR}/ DESTINATION system/fonts FILES_MATCHING PATTERN "*.ttf")
install(FILES ${SOURCE_DIR}/LICENSE DESTINATION system/fonts/licences RENAME liberation.txt)

# fontconfig: Pyro's settings, linked into fontconfig's conf.d (the port's
# prefix: cmake/ports/30-cairo.cmake), and the boot-time fc-cache service
install(FILES pyro.conf DESTINATION system/config/fonts)
install(CODE "
  set(root \$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX})
  file(MAKE_DIRECTORY \${root}${SYLLABLE_FONTCONFIG_PREFIX}/etc/fonts/conf.d)
  file(CREATE_LINK /system/config/fonts/pyro.conf
    \${root}${SYLLABLE_FONTCONFIG_PREFIX}/etc/fonts/conf.d/52-pyro.conf SYMBOLIC)")
install(FILES fontcache DESTINATION system/config/services)
