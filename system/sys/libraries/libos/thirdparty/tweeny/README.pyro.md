# tweeny, vendored for libos

Tweeny is a header-only C++ inbetweening library: keyframed tweens of any
arithmetic values, with the Penner easing functions.  libos's os::animate
(gui/animate.cpp) is built on it.

- Source: https://github.com/mobius3/tweeny
- Version: v4.2.0, the release tarball
  https://github.com/mobius3/tweeny/archive/refs/tags/v4.2.0.tar.gz
- Licence: MIT, in LICENSE beside this file
- Taken: include/tweeny/ only, unmodified

Tweeny 4 needs C++17.  Only gui/animate.cpp includes it, and only that file
is built with -std=gnu++17 (see libos's CMakeLists.txt); libos's public
headers never include it, so programs using os::animate build as before.

To update: replace include/ and LICENSE from a newer release, change the
version above, and run the AnimateTest suite in LibosGuiTests.
