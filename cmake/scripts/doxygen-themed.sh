#!/bin/sh
# doxygen-themed.sh DOXYGEN DOXYFILE OVERRIDES THEME WORK: runs Doxygen on
# DOXYFILE (in the current directory, which its paths are relative to) with
# OVERRIDES (a file of TAG=value lines, cmake/Documentation.cmake's) and
# Pyro's theme from THEME (cmake/doxygen-theme): Doxygen's own header with
# the bar (bar.html) after <body>, api.css as the extra stylesheet, and the
# logo next to the pages.  WORK is a directory for the files it makes.
#
# The same steps as the website's (Syllable-Build-System/release/make-docs.sh),
# with the image's bar in place of the site's.
set -e
dox=$1 doxyfile=$2 over=$3 theme=$4 work=$5
mkdir -p "$work"

# The set's title, for the bar: PROJECT_NAME, without its quotes
title=$(sed -n 's/^PROJECT_NAME[[:space:]]*=[[:space:]]*//p' "$doxyfile" | head -1 | sed 's/^"\(.*\)"[[:space:]]*$/\1/')

cat "$doxyfile" "$over" > "$work/doxyfile"
# Doxygen's header for these settings (the colours included), the bar after <body>
( cd "$work" && "$dox" -w html header.html footer.html style.css doxyfile > /dev/null 2>&1 )
sed "s|@TITLE@|$title|g" "$theme/bar.html" > "$work/bar.html"
sed "/<body>/r $work/bar.html" "$work/header.html" > "$work/header-bar.html"
printf '%s\n' "HTML_HEADER=$work/header-bar.html" \
  "HTML_EXTRA_STYLESHEET=$theme/api.css" \
  "HTML_EXTRA_FILES+=$theme/pyro-logo.png" >> "$work/doxyfile"
exec "$dox" "$work/doxyfile"
