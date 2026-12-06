# GRUB 2 and the boot image: what's left

Written 10 Nov 2026, pruned 6 Dec 2026 to the remaining work. The full
evaluation and the step-by-step notes are in git history (d19f7d2b and
earlier).

## Done

GRUB 2.12 boots Pyro (built by `cmake/Grub.cmake` with the two AFS patches in
`system/sys/boot/grub2/patches`), the menu has the flame theme, the kernel
draws its own splash with a progress bar (`kernel/bootsplash.c`) instead of
the blue screen, and the release CD and installer use GRUB 2 (landed in #41,
d19f7d2b). Tested in QEMU only.

## Remaining

In rough order:

1. **Test on the Mac and on hardware.** Run `sb image` and `sb boot-test`,
   `sb run` at 2 GiB and 4 GiB (risk table: the low-memory info block), a
   full `sb release` with the installer run end to end in QEMU, and at least
   one real BIOS machine (or UEFI with CSM). The installer window didn't come
   up in the CD test here, but that test used a dev tree, not a release
   build, so a real `sb release` is needed to know.
2. **Send the two AFS patches upstream** to grub-devel: double-indirect
   reads, and the uninitialized free in `find_file()`.
3. **Show init's servers on the progress bar.** Today the bar fills when init
   starts, so the appserver, input server, registrar and the rest start
   behind a full bar.
   - a. Init reports, the kernel draws (about a day). Add a small device such
     as `/dev/misc/bootsplash`. Init writes lines to it such as
     `step 3/7 Starting input server` or `fail Input server`. The kernel moves
     the bar and writes the line under it with its 8x16 font. The servers
     themselves don't change.
   - b. Split the bar. The kernel's own work (modules, root mount, drivers)
     takes the first half. Each server in init's start list takes an equal
     share of the rest, so adding a server adds a step. This fits the server
     list in `init-server-design-2026-11-08.md`.
   - c. Hand the screen over later. The kernel keeps the splash up until the
     appserver opens its graphics driver, not until init starts. Servers
     started before the appserver then show on the splash. For those started
     after it, the appserver or the login window draws the same picture and
     bar and continues. This is the bigger part, because it changes the
     appserver.
4. **Close the black gaps.** There's about half a second of black while GRUB
   loads the kernel and modules, and about a second while the appserver
   switches modes before the login screen. 3c fixes the second.
5. **Splash at other resolutions.** At a mode other than 1024x768, the picture
   is centred, or cropped if the screen is smaller. A second picture for
   800x600, or scaling in `make-splash.py`, would cover that.
6. **Clean up the old boot loader.** Remove `system/sys/boot/grub` (GRUB 0.92),
   the Builder `grub-0.9x`/`grub-1.96` ports, the GCC 3.4.3 step in
   `auto-build/build.sh`, and the old Ruby installer's `grub-gen.rb` and
   `do_install.rb` GRUB code (`system/build-tools/scripts/install`).
7. **Optional:**
   - A hybrid USB image of the release (`grub-mkrescue`, or isohybrid's MBR).
   - `timeout_style=hidden` for a picture-only boot, with Esc or Shift to
     open the menu.
