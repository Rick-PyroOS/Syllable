#!/bin/bash
# build-ports.sh [BUILD_DIR]: the ports phase (the `ports` target), with
# retries, for ports that fail now and then (a mirror that times out, a make
# that races).  sb ports, sb build, sb image and make-release.sh run it.
#
#   attempt 1  build `ports`; ninja keeps going past a failure (-k 0), so
#              one failed port doesn't stop the ports that don't need it
#   retry 1    the failed ports again, as they are (a download or a race
#              usually works the second time)
#   retry 2+   the failed ports from scratch: their step stamps and build
#              folder removed, so they are unpacked (from the downloads
#              folder), patched, configured and built again; ninja -j1, so
#              nothing else runs beside them
#
# SB_PORTS_RETRIES   retries after the first attempt (default 2; 0: none)
# SB_PORTS_KEEP_GOING=1  exit 0 even if ports still fail, so the OS build
#              goes on (what needs a failed port fails there)
# Logs: BUILD_DIR/ports-logs/attempt-N.log; each port's own logs are in its
# stamp folder (<name>-build-out.log, <name>-build-err.log).
set -u -o pipefail
build=${1:-/build}
retries=${SB_PORTS_RETRIES:-2}
keep_going=${SB_PORTS_KEEP_GOING:-0}
case $retries in ''|*[!0-9]*) echo "build-ports: SB_PORTS_RETRIES must be a number, not '$retries'" >&2; exit 2 ;; esac
logs=$build/ports-logs
mkdir -p "$logs"
rm -f "$logs"/attempt-*.log

# failed_ports LOG: the targets in LOG's ninja "FAILED:" lines, one per line.
# An ExternalProject's step is .../src/NAME-stamp/NAME-STEP; glibc's and
# gccrt's is ports/NAME/stamp.  A failure that is neither (libdl,
# libpthread...) prints "?": the whole ports target is tried again.
failed_ports(){
  sed 's/\x1b\[[0-9;]*m//g' "$1" | grep '^FAILED: ' | while read -r line; do
    n=$(printf '%s\n' "$line" | grep -oE '/src/[^/ ]+-stamp/' | head -1 | sed 's#^/src/##; s#-stamp/$##')
    [ -n "$n" ] || n=$(printf '%s\n' "$line" | grep -oE '(^|[ /])ports/[^/ ]+/stamp' | head -1 | sed 's#^[ /]*ports/##; s#/stamp$##')
    printf '%s\n' "${n:-?}"
  done | sort -u
}

# fresh NAME: make ninja run NAME's steps again from the download on
fresh(){
  local n=$1 stamp
  stamp=$(find "$build" -type d -name "$n-stamp" -path "*/src/*" 2>/dev/null | head -1)
  [ -n "$stamp" ] || { echo "build-ports: $n: no stamp folder, retried as it is"; return 0; }
  echo "build-ports: $n: from scratch ($stamp)"
  local s
  for s in download update patch configure build install done; do
    rm -f "$stamp/$n-$s"
  done
  # an out-of-source build folder (NAME-build beside NAME-stamp)
  local bin=${stamp%-stamp}-build
  if [ -d "$bin" ]; then find "$bin" -mindepth 1 -delete; fi
}

targets=ports
attempt=0
total=$((retries + 1))
while :; do
  attempt=$((attempt + 1))
  log=$logs/attempt-$attempt.log
  extra=()
  [ $attempt -ge 3 ] && extra=(-j1)
  echo "build-ports: attempt $attempt of $total: $targets"
  if cmake --build "$build" --target $targets -- -k 0 ${extra[@]+"${extra[@]}"} 2>&1 | tee "$log"; then
    if [ $attempt -gt 1 ]; then
      # what failed before may have left something else unbuilt: one last
      # pass over the whole target (a no-op when all is built)
      cmake --build "$build" --target ports || { echo "build-ports: the ports target still fails" >&2; exit 1; }
      echo "build-ports: all ports built (after $attempt attempts; logs in $logs)"
    fi
    exit 0
  fi
  failed=$(failed_ports "$log")
  if [ $attempt -ge $total ]; then break; fi
  if [ -z "$failed" ] || printf '%s\n' "$failed" | grep -qx '?'; then
    targets=ports
  else
    targets=$(printf '%s\n' "$failed" | xargs)
  fi
  echo "build-ports: failed: $(printf '%s\n' "${failed:-(no FAILED: line; see $log)}" | xargs)"
  if [ $attempt -ge 2 ] && [ "$targets" != ports ]; then
    for n in $targets; do fresh "$n"; done
  fi
done

echo "build-ports: these ports still fail after $total attempt(s):" >&2
for n in ${failed:-?}; do
  if [ "$n" = "?" ]; then echo "  (not a port: see $log)" >&2; continue; fi
  stamp=$(find "$build" -type d -name "$n-stamp" -path "*/src/*" 2>/dev/null | head -1)
  echo "  $n${stamp:+  logs: $stamp/$n-*.log}" >&2
done
echo "  every attempt: $logs/attempt-*.log" >&2
if [ "$keep_going" = 1 ]; then
  echo "build-ports: SB_PORTS_KEEP_GOING=1: going on without them" >&2
  exit 0
fi
exit 1
