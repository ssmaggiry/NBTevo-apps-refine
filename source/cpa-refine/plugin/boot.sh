#!/bin/ksh
# CarPlay Advanced Settings (plugin CarPlayMenu): the links its switches need, made before the HMI starts.
#
# The switches are files in $D (the plugin writes them; this script only reads them). Two of them work through path-manager links
# (ln -sP), which the system forgets at every reboot, so this runs at every boot, before the HMI and before the CarPlay drivers:
#   one line at the top of /bin/start_screen.sh (carplay-advanced.sh install); the HMI process needs /dev/screen, which that script
#   creates, so the line always runs first
# It is also run by restart.sh ("Restart to apply"). Running it twice is harmless: a link is replaced, never a real file.
# In the car /var (-> /fs/sda1), /opt/hmi/data and the HMI's rw (-> ID5) are path-manager links the launcher makes AFTER
# /bin/start_screen.sh runs (seen on HMI ID5_1703-490), so at boot the switches are read from the disk itself; the links made here
# point there too. The disk is mounted long before (devb-sdmmc, fs-qnx6 /fs/sda1).
D=${CPM_DIR:-/var/opt/hmi/data/rw/carplaymenu}          # CPM_DIR, CPM_PLUGIN_DIR, CPM_LOG: tests only
[ -d $D ] || D=/fs/sda1/opt/hmi/data/ID5/carplaymenu
PL=${CPM_PLUGIN_DIR:-${D%/carplaymenu}/Plugins/CarPlayMenu}
LOG=${CPM_LOG:-/dev/shmem/carplaymenu.log}
# v1.5.02: the logs kept on the disk ($D/logs): every line here, the plugin's (cpm.cpp) and usb.sh's go to the same name there too.
# At a boot (not while the HMI runs: the installer's relink) each turns into .1, the .1 into .2 ... .4: this boot and the four before.
K=$D/logs
BOOT=1
[ "$(pidin -p HmiMain3D 2>/dev/null | grep -c HmiMain3D)" != 0 ] && BOOT=
# CPA Refine 1.3.6 (the owner, 2026-12-21: a few iDrive restarts in a row, as after a USB update, pushed the drive's logs out of the
# five): a boot that did not run a minute with the plugin ($D/boot_pending still there, see the bootloop guard below: an iDrive
# restart right after a start, a reset or a power cut) takes no place of its own. Its files stay and this boot goes on in them after a
# "--- next boot" line (the widget's cpa-widget.log too). Not for a file past 1 MB: that one turns as before.
ksize() {  # the size from ls (wc not seen working on hu-omap), else 0
  set -f
  set -- $(ls -ld "$1" 2>/dev/null)
  set +f
  case $5 in [0-9]*) echo "$5" ;; *) echo 0 ;; esac
}
if [ -n "$BOOT" ] && mkdir -p $K 2>/dev/null; then
  if [ -f $D/boot_pending ]; then
    # the widget turns cpa-widget.log into .1 only at its first start of a boot (no carplaymenu-widget.started), so
    # marked started here, it goes on in the same file
    if [ -f $K/cpa-widget.log ] && [ "$(ksize $K/cpa-widget.log)" -lt 1048576 ]; then
      echo "--- next boot (the boot above did not run a minute: kept in the same file) ---" >> $K/cpa-widget.log
      echo 1 > ${CPM_WIDGET_STARTED:-/dev/shmem/carplaymenu-widget.started} 2>/dev/null
    fi
  fi
  for b in carplaymenu.log carplaymenu-usb.log carplaymenu-update.log; do
    if [ -f $D/boot_pending ] && [ -f $K/$b ] && [ "$(ksize $K/$b)" -lt 1048576 ]; then
      echo "--- next boot (the boot above did not run a minute: kept in the same file) ---" >> $K/$b
      continue
    fi
    for n in 3 2 1; do [ -f $K/$b.$n ] && mv -f $K/$b.$n $K/$b.$((n + 1)); done
    [ -f $K/$b ] && mv -f $K/$b $K/$b.1
  done
fi
log() { echo "CarPlayMenu: boot.sh: $*" >> $LOG; echo "CarPlayMenu: boot.sh: $*" >> $K/carplaymenu.log 2>/dev/null; }
on=; for f in fullscreen remap_knob remap_touchpad two_finger media_gestures hud_guidance; do [ -f $D/$f ] && on="$on $f"; done
log "start, switches in $D:${on:- none}"

# Bootloop guard. This script writes $D/boot_pending at every boot; the plugin deletes it once the HMI has run with it for a minute
# (kStableS in cpm.cpp), and "Restart to apply" deletes it before its reboot. Still there at the next boot = that boot failed (an HMI
# crash and watchdog reset, or a power cut within the first minute). $D/boot_strikes counts failed boots in a row:
# CPA Refine 1.3.2_Test: 2 in a row (was 3), and it runs for the HUD-only menu too (until 1.2.0 hud_only skipped it, so 1.3.1_Test's
# widget resets went on until the unit's own ResetBasicState, 2026-12-18). This G30 build's menu is started by the HMI at every boot
# (the car is coded for apps), so its minute timer (cpm.cpp startStableTimer) clears boot_pending. A USB install leaves safe mode.
#   * 2 in a row: SAFE MODE ($D/safe_mode): no links from here, and the plugin applies none of its switches (no code patches, no
#     hooks); the menu still works. It stays until "Restart to apply" (the plugin deletes safe_mode) or `rm $D/safe_mode`.
#   * 2 more in a row while in safe mode (the plugin itself is the problem): the plugin is disabled, its manifest renamed to
#     CarPlayMenu.manifest.disabled. Rename it back to enable it again.
# One failed boot alone changes nothing (before, it disabled the plugin at once).
# Only at boot: run while HmiMain3D is up (the installer's relink) it leaves the count and boot_pending alone.
guard() {
  n=0; [ -f $D/boot_strikes ] && read n < $D/boot_strikes
  case "$n" in [0-9]|[0-9][0-9]) ;; *) n=0 ;; esac
  if [ -f $D/boot_pending ]; then n=$((n + 1)); log "the last boot did not run a minute with the plugin (failed boots in a row: $n)"; else n=0; fi
  if [ $n -ge 2 ]; then
    if [ ! -f $D/safe_mode ]; then
      echo 1 > $D/safe_mode && log "SAFE MODE: $n failed boots in a row; the switches are not applied until Restart to apply"
    elif [ -f $PL/CarPlayMenu.manifest ]; then
      mv $PL/CarPlayMenu.manifest $PL/CarPlayMenu.manifest.disabled && log "PLUGIN DISABLED: $n failed boots in a row in safe mode"
    fi
    n=0
  fi
  echo $n > $D/boot_strikes
  rm -f $D/boot_pending
  [ -f $PL/CarPlayMenu.manifest ] && echo 1 > $D/boot_pending
}
if [ -z "$BOOT" ]; then
  log "HMI running: not a boot, bootloop guard left as it is"
else
  guard
fi
# CPA Refine 1.3.2_Test: the safe-drive HUD widget (src/widget.h, libcpprobe.so with CPM_WIDGET=1; NEXTHUD's way of starting its
# loop): one keeper a boot, in safe mode only for the menu's USB rows (1.4.3_Test: CPM_WIDGET=2). The loop reads the menu's switch (hud_widget) itself and only waits while it is off, so
# the menu's change applies within 2 s. If it ends, it is started again after 10 s, five times a boot at most; each end is logged,
# and its alive file goes, so the KOMBI worker's arrows come back by themselves (rgkombi.cpp). Its own guard (widget_live) turns the
# widget off after one boot that ended while it held the HUD. Tests: only with CPM_WIDGET_TEST=1.
WPID=${CPM_WPID:-/dev/shmem/carplaymenu-widget.pid}
if [ -n "$BOOT" ] && { [ -z "$CPM_DIR" ] || [ -n "$CPM_WIDGET_TEST" ]; } && [ -f $PL/libcpprobe.so ]; then
  w=1; [ -f $D/safe_mode ] && w=2  # 1.4.3_Test: in safe mode only the menu's USB rows, nothing on the HUD
  h=$(cat $WPID 2>/dev/null)
  case "$h" in ''|*[!0-9]*) h= ;; esac
  if [ -n "$h" ] && kill -0 "$h" 2>/dev/null; then
    log "HUD widget already running (keeper pid $h)"
  else
    (
      trap '' HUP
      n=0
      while [ $n -lt 5 ]; do
        CPM_WIDGET=$w LD_PRELOAD=$PL/libcpprobe.so ${CPM_PROBE_HOST:-/bin/cat} < /dev/null > /dev/null 2>&1
        r=$?
        n=$((n + 1))
        echo "CarPlayMenu: boot.sh: HUD widget ended ($r), run $n of 5$( [ $n -lt 5 ] && echo ': again in 10 s')" >> $LOG
        rm -f /dev/shmem/carplaymenu-widget.alive
        sleep 10
      done
    ) > /dev/null 2>&1 < /dev/null &
    echo $! > $WPID
    log "HUD widget started (keeper pid $!)$([ $w = 2 ] && echo ', USB rows only')"
  fi
fi
if [ -f $D/safe_mode ]; then log "safe mode: no links, no HUD widget"; exit 0; fi

# relink <file in $D> <system path> <switch>: the system path resolves to our file while the switch is on, to the original otherwise
relink() {
  [ -L "$2" ] && rm -f "$2"          # only an earlier path-manager link, never the real file
  [ -f "$D/$3" ] && [ -f "$D/$1" ] && ln -sP "$D/$1" "$2" && log "linked $2 -> $D/$1"
}

# Enable fullscreen: the MINI iDrive 5 layout with the wide CarPlay slot (written by the plugin, src/pbwpatch.h)
# The HMI reads it as /opt/hmi/data/ro/... (-ro=, starter.cfg); /opt/hmi/data may not exist yet at boot, so both spellings are linked
# (ln -sP does not need the path to exist; the longer registered path wins)
relink Spec_State_Merged.pbw /opt/hmi/data/ro/mini/id5/widget/generated/Spec_State_Merged.pbw fullscreen
relink Spec_State_Merged.pbw /opt/hmi/ID5/data/ro/mini/id5/widget/generated/Spec_State_Merged.pbw fullscreen
# ... on a BMW the HMI's common layout instead (the plugin writes one of the two files, by the car's brand)
relink Spec_State_Merged-common.pbw /opt/hmi/data/ro/common/widget/generated/Spec_State_Merged.pbw fullscreen
relink Spec_State_Merged-common.pbw /opt/hmi/ID5/data/ro/common/widget/generated/Spec_State_Merged.pbw fullscreen
# carplay.ini as the plugin wrote it for what is on (1180 wide for fullscreen, NudgeSupport for the knob directions; Connectivity reads
# it when it starts). The plugin deletes its copy when nothing needs it, so the file itself is the switch.
relink carplay.ini /opt/conn/data/carplay/carplay.ini carplay.ini
# ... and Connectivity's working copy, which is what CarPlay reads (once, when Connectivity starts): NudgeSupport, the touchpad. Connectivity
# writes it from the template only when coded values change, so the template above alone never reached CarPlay in the car (2026-11-12).
# /var is not there yet at boot: the link is registered anyway, and the longer path wins once the launcher links /var.
relink carplay-conn.ini /var/opt/conn/carplay/carplay.ini carplay-conn.ini

# Add route guidance to HUD: mm-ipod with librghook.so, so the iPhone sends route guidance (script and binary copy by the plugin)
# CPA Refine 1.4.3_Test (the car, 2026-12-23: with the switch off "Copy logs" said "Needs a CarPlay connection"): always, not only with
# hud_guidance: the song, the widget and the menu's USB rows come from there too; rgkombi.cpp draws no arrows without the switch
relink mm-ipod /opt/conn/bin/carplay/mm-ipod bin/mm-ipod

# CPA Refine 1.1.6, 1.2.0: the CarPlay voice patch. The installer made $D/voice/Connectivity, a patched copy of the one known
# Connectivity build (src/probe.cpp voiceMake): the CarPlay voice with no destination too (1.2.0: only that; 1.1.6's duck level 1.0
# is out, and its copy is not linked). Connectivity starts after boot.sh (the car, 2026-12-17), so the link is in place. Linked here at every boot, after libcpprobe.so's quick check (CPM_VOICE=check: sizes and the patched words of both; no hashing)
# that the system file is still that build and the copy patched. No copy, or a firmware update: no link, the original runs.
# Rollback: an earlier CPA Refine (its install moves this settings folder away and its boot.sh makes no such link), or rm -r $D/voice.
CONN=${CPM_CONNECTIVITY:-/opt/conn/bin/Connectivity}   # CPM_CONNECTIVITY, CPM_PROBE_HOST: tests only
[ -L "$CONN" ] && rm -f "$CONN"           # an earlier link (only the path-manager link, never the real file)
if [ -f $D/voice/Connectivity ]; then
  vc=$(CPM_VOICE=check CPM_VOICE_SRC="$CONN" CPM_VOICE_DST=$D/voice/Connectivity LD_PRELOAD=$PL/libcpprobe.so \
       ${CPM_PROBE_HOST:-/bin/cat} < /dev/null 2>/dev/null)
  case "$vc" in
    voice=ok*) ln -sP $D/voice/Connectivity "$CONN" && log "linked $CONN -> $D/voice/Connectivity (CarPlay voice patch)" ;;
    *) log "CarPlay voice patch not linked: ${vc:-no answer from libcpprobe.so}" ;;
  esac
fi

# Knob directions and two-finger touchpad: Connectivity with libcppinch.so (the plugin writes the wrapper $D/Connectivity while a
# controller or touchpad option is on, and deletes it otherwise). Whether Connectivity was already running is logged: then it only gets
# the library from the next boot.
if [ -f $D/Connectivity ] && [ -f $D/bin/Connectivity ]; then
  [ "$(pidin -p Connectivity 2>/dev/null | grep -c Connectivity)" != 0 ] && log "Connectivity was already running"
  relink Connectivity /opt/conn/bin/Connectivity Connectivity
fi
exit 0
