# TODO: USB keyboard lock LEDs (NumLock / CapsLock / ScrollLock)

Status as of 2026-11-29 (feat/input-server, Syllable).

## Current behaviour
- NumLock at startup works for lock *state* on all keyboards. The input server seeds `g_nLock` from the keymap's `InitialLocks` (`os::SetInitialLocks()`, called from `InputServer::LoadKeymap()` for the first keymap), so on a USB keyboard the keypad types digits at boot.
- USB keyboards never light any lock LED, at startup or when a lock key is pressed.

## Why
- `system/sys/servers/inputserver/devices/usbkeyboard/keyboard.cpp`: `SetLED()` is `/* TODO: */` (`:127`) and `InitCheck()` says `/* TODO: LEDS */` (`:209`).
- The kernel `usb_hid` driver (`system/sys/kernel/drivers/input/usb_hid/hid.c`) has no LED support. `usbkeyb_ioctl()` (`:164`) just returns 0, and the driver never sends a HID output report: it only reads the interrupt-in reports.
- The appserver's own `system/sys/appserver/appserver/drivers/input/usbkeyboard/keyboard.cpp` doesn't set LEDs either: its `SetLED()` (`:94`) is `/* TODO: */` too.

## What's needed
1. Kernel `usb_hid`: add an LED ioctl. Either reuse the PS/2 codes in `system/sys/include/syllable/posix/ioctl.h` (`IOCTL_KBD_LEDRST` at `:93`, then `NUMLOC`, `CAPLOC`, `SCRLOC`, which toggle, as `ps2.c` handles them), or better, add a "set absolute" variant. On each call, send a HID output report on the keyboard's interface: a SET_REPORT control request (bmRequestType 0x21, bRequest 0x09, wValue 0x0200, wIndex = interface number, 1 byte) through `g_psBus->control_msg()`. `hid.c:484` uses `control_msg` for GET_DESCRIPTOR and is a model. Keyboards that use report IDs need the ID in wValue's low byte and as the first data byte. The LED bits in the boot protocol are 0x01 NumLock, 0x02 CapsLock, 0x04 ScrollLock and 0x08 Compose. Note the order differs from PS/2 (`ps2.c` `g_nKbdLedStatus`), which uses 0x01 Scroll, 0x02 Num and 0x04 Caps.
2. Track the LED state per device in the driver, so that several USB keyboards each get the report. Today the driver has one global key buffer (`g_pKeybBuffer`, read through `/dev/input/usb_keyboard`) for all USB keyboards, so the LED state has to live in the per-device HID struct rather than next to it.
3. Inputserver `devices/usbkeyboard/keyboard.cpp`: in `InitCheck()`, do the same per-bit LED setup as the PS/2 device (`devices/keyboard/keyboard.cpp`: LEDRST, then one ioctl per `m_nLockSetting` bit). In `SetLED()`, toggle on the lock key raw codes 0x3b (Caps), 0x22 (Num) and 0x0f (Scroll), as the PS/2 device does.
4. Hot-plug: a USB keyboard plugged in after boot should get the current locks, not `InitialLocks`. Either the kernel driver sends its current LED state when a keyboard attaches, or the input server needs a getter for `g_nLock` (only `os::SetInitialLocks()` exists now).
5. ~~Optional: make the appserver USB keyboard driver match, for `appserver_input_drivers=true`.~~ Not needed: the appserver's input drivers were removed on 2026-12-01.

## Test
QEMU with `-device usb-kbd`, American keymap (`InitialLocks = NumLock`). QEMU doesn't show the guest's keyboard LEDs, so either log the SET_REPORT byte from `hid.c` with `printk`, or pass a real USB keyboard through to the guest. The NumLock LED (or the logged byte, 0x01) should be on at boot. Pressing NumLock should turn the LED off and the keypad should give arrows. Caps and Scroll should toggle their LEDs.
