# hu_side.ksh - HU Backup Tool, head unit side (QNX ksh / pdksh compatible)
# NBTevo Installer 1.4.0: HU Backup Tool v1.1 + the car's VIN hash in manifest.txt (HUB_VINHASH, vin_sha256=)
# and the HMI version line (HUB_FW, firmware=)
# ASCII only, LF only. The PC tool prepends HUB_* variables and appends
# "hub_init", data heredocs and "hub_main". Do not run it by hand.

set -f
T='	'
NL='
'
OIFS=" $T$NL"
IFS=$OIFS
HUB_VER=1.1

log()  { print -r -- "$*"; }
kv()   { print -r -- "@@KV $1=$2"; }
die()  { print -r -- "@@ERR $*"; print -r -- "@@RESULT FAIL"; exit 1; }
has()  { whence "$1" >/dev/null 2>&1; }

# ---------- init ----------
find_usb() {
  typeset u
  USB=""
  if [ -n "$HUB_USB" ] && [ -d "$HUB_USB" ]; then
    USB=$HUB_USB
  else
    set +f; set -- /mnt/umass*; set -f
    for u in "$@"; do
      [ -d "$u" ] || continue
      if ( : > "$u/.hub_wtest" ) 2>/dev/null; then
        rm -f "$u/.hub_wtest"; USB=$u; break
      fi
    done
  fi
  if [ -n "$USB" ]; then
    HB="$USB/hu-back"
    mkdir -p "$HB" 2>/dev/null
  fi
}

hub_init() {
  find_usb
  if [ "$HUB_ACTION" != env ] && [ -z "$USB" ]; then
    die "USB not found (/mnt/umass*)"
  fi
  HUB_TMP=/tmp/hub_tmp_$$
  if ! mkdir -p "$HUB_TMP" 2>/dev/null || ! ( : > "$HUB_TMP/.w" ) 2>/dev/null; then
    [ -n "$USB" ] || die "no writable temp dir"
    HUB_TMP="$HB/.tmp_$$"
    mkdir -p "$HUB_TMP" || die "no writable temp dir"
  fi
  trap 'rm -rf "$HUB_TMP"' EXIT
  HASHM=none
  if has cksum; then HASHM=cksum
  elif has md5; then HASHM=md5
  elif has sum; then HASHM=sum
  elif has openssl; then HASHM=openssl
  fi
  CMPM=size
  if has cmp; then CMPM=cmp
  elif has diff; then CMPM=diff
  elif [ "$HASHM" != none ]; then CMPM=hash
  fi
  [ -n "$HUB_FORCE_HASHM" ] && HASHM=$HUB_FORCE_HASHM
  [ -n "$HUB_FORCE_CMPM" ] && CMPM=$HUB_FORCE_CMPM
  LSOPT=-ldn
  ls -ldn / >/dev/null 2>&1 || LSOPT=-ld
}

read_scope() {
  typeset k v
  FULL=""; PAIR=""; EXCL=""; INV=""; PROT=""; SCAN=""
  [ -f "$HUB_TMP/scope.txt" ] || return 0
  while read -r k v; do
    case "$k" in
      full)      FULL="$FULL$v$NL" ;;
      pair)      PAIR="$PAIR$v$NL" ;;
      exclude)   EXCL="$EXCL$v$NL" ;;
      inventory) INV="$INV$v$NL" ;;
      protect)   PROT="$PROT$v$NL" ;;
      scan)      SCAN="$SCAN$v$NL" ;;
    esac
  done < "$HUB_TMP/scope.txt"
}

# ---------- helpers ----------
is_excl() {
  typeset e
  IFS=$NL
  for e in $EXCL; do
    IFS=$OIFS
    case "$1" in "$e"|"$e"/*) return 0 ;; esac
  done
  IFS=$OIFS
  return 1
}

# in_list PATH LIST -> 0 if PATH is one of LIST roots or below
in_list() {
  typeset e
  IFS=$NL
  for e in $2; do
    IFS=$OIFS
    case "$1" in "$e"|"$e"/*) return 0 ;; esac
  done
  IFS=$OIFS
  return 1
}

# stat_p PATH -> SM(mode string) SU SG SS(size) ST(type char: - d l c b p s)
stat_p() {
  typeset l
  l=$(ls $LSOPT "$1" 2>/dev/null)
  [ -n "$l" ] || return 1
  set -- $l
  SM=$1; SU=$3; SG=$4; SS=$5
  ST=${SM%"${SM#?}"}
  return 0
}

sumf() {
  typeset l w
  case "$HASHM" in
    cksum)
      l=$(cksum "$1" 2>/dev/null)
      if [ -n "$l" ]; then set -- $l; print -r -- "$1"; return; fi ;;
    md5)
      l=$(md5 "$1" 2>/dev/null)
      for w in $l; do
        if [ ${#w} -eq 32 ]; then
          case "$w" in *[!0-9a-fA-F]*) ;; *) print -r -- "$w"; return ;; esac
        fi
      done ;;
    sum)
      l=$(sum "$1" 2>/dev/null)
      if [ -n "$l" ]; then set -- $l; print -r -- "$1.$2"; return; fi ;;
    openssl)
      l=$(openssl md5 "$1" 2>/dev/null)
      if [ -n "$l" ]; then set -- $l; eval "print -r -- \"\${$#}\""; return; fi ;;
  esac
  print -r -- "-"
}

size_of() {
  typeset l
  l=$(ls -ld "$1" 2>/dev/null)
  [ -n "$l" ] || { print -r -- "?"; return; }
  set -- $l
  print -r -- "$5"
}

# same_file A B -> 0 if contents equal (byte compare when possible)
same_file() {
  typeset a b
  case "$CMPM" in
    cmp)  cmp -s "$1" "$2" ;;
    diff) diff "$1" "$2" >/dev/null 2>&1 ;;
    hash) a=$(sumf "$1"); b=$(sumf "$2"); [ "$a" != "-" ] && [ "$a" = "$b" ] ;;
    *)    a=$(size_of "$1"); b=$(size_of "$2"); [ "$a" != "?" ] && [ "$a" = "$b" ] ;;
  esac
}

# resolve_root PATH -> real path if PATH is a symlink
resolve_root() {
  typeset r=$1 real l
  if [ -L "$r" ]; then
    real=$(cd "$r" 2>/dev/null && pwd -P 2>/dev/null)
    if [ -z "$real" ]; then
      l=$(ls -ld "$r" 2>/dev/null); real=${l#* -> }
      case "$real" in /*) ;; *) real="${r%/*}/$real" ;; esac
    fi
    print -r -- "$real"
  else
    print -r -- "$r"
  fi
}

# real_roots LIST -> resolved, de-duplicated list (newline separated)
real_roots() {
  typeset r x out=""
  IFS=$NL
  for r in $1; do
    IFS=$OIFS
    x=$(resolve_root "$r")
    in_list "$x" "$out" || out="$out$x$NL"
  done
  IFS=$OIFS
  print -r -- "$out"
}

# mode2oct "-rwsr-xr-x" -> 4755
mode2oct() {
  typeset m=$1 c1 c2 c3 v sp=0 out="" n=0
  m=${m#?}
  while [ $n -lt 3 ]; do
    c1=${m%"${m#?}"}; m=${m#?}
    c2=${m%"${m#?}"}; m=${m#?}
    c3=${m%"${m#?}"}; m=${m#?}
    v=0
    [ "$c1" = r ] && v=$((v+4))
    [ "$c2" = w ] && v=$((v+2))
    case "$c3" in
      x) v=$((v+1)) ;;
      s) v=$((v+1)); [ $n -eq 0 ] && sp=$((sp+4)); [ $n -eq 1 ] && sp=$((sp+2)) ;;
      S) [ $n -eq 0 ] && sp=$((sp+4)); [ $n -eq 1 ] && sp=$((sp+2)) ;;
      t) v=$((v+1)); sp=$((sp+1)) ;;
      T) sp=$((sp+1)) ;;
    esac
    out="$out$v"
    n=$((n+1))
  done
  print -r -- "$sp$out"
}

is_safe() {
  case "$1" in
    *[!A-Za-z0-9._/@+=,~\ -]*) return 1 ;;
  esac
  return 0
}

# copy_one PATH DESTDIR  (appends to DESTDIR/index.tsv, updates counters)
copy_one() {
  typeset p=$1 d=$2 st s1 s2 l tgt try
  case "$p" in *"$T"*|*"$NL"*) NE=$((NE+1)); log "!! bad name skipped: $p"; return ;; esac
  if ! stat_p "$p"; then NE=$((NE+1)); log "!! stat failed: $p"; return; fi
  case "$ST" in
    d)
      print -r -- "d$T$SM$T$SU$T$SG$T-$T-$T-$T$p" >> "$d/index.tsv"
      ND=$((ND+1)) ;;
    -)
      if is_safe "$p" && [ ! -e "$d/files$p" ]; then
        st="files$p"
      else
        ENC=$((ENC+1)); st="enc/$ENC"
      fi
      mkdir -p "$d/${st%/*}" 2>/dev/null
      try=0
      while :; do
        try=$((try+1))
        if ! cp "$p" "$d/$st" 2>/dev/null; then
          NE=$((NE+1)); log "!! copy failed: $p"; return
        fi
        same_file "$p" "$d/$st" && break
        if [ $try -ge 2 ]; then
          NW=$((NW+1)); log "~~ file changing while copied (kept copy): $p"
          break
        fi
      done
      s1=$(sumf "$d/$st")
      stat_p "$p"
      print -r -- "f$T$SM$T$SU$T$SG$T$SS$T$s1$T$st$T$p" >> "$d/index.tsv"
      NF=$((NF+1)) ;;
    l)
      l=$(ls -ld "$p" 2>/dev/null); tgt=${l#* -> }
      print -r -- "l$T$SM$T$SU$T$SG$T-$T-$T$tgt$T$p" >> "$d/index.tsv"
      NLK=$((NLK+1)) ;;
    *)
      NS=$((NS+1)); log "-- special file skipped: $p" ;;
  esac
}

walk() {
  typeset r=$1 d=$2 p n=0
  find "$r" > "$HUB_TMP/walk.txt" 2>/dev/null
  while IFS= read -r p; do
    is_excl "$p" && continue
    copy_one "$p" "$d"
    n=$((n+1))
    [ $((n % 100)) -eq 0 ] && print -r -- "@@PROG $n $r"
  done < "$HUB_TMP/walk.txt"
}

usb_avail_kb() {
  typeset l last=""
  has df || { print -r -- "?"; return; }
  df -k "$USB" > "$HUB_TMP/df.txt" 2>/dev/null || { print -r -- "?"; return; }
  while read -r l; do last=$l; done < "$HUB_TMP/df.txt"
  set -- $last
  case "$4" in *[!0-9]*|"") print -r -- "?" ;; *) print -r -- "$4" ;; esac
}

need_kb() {
  typeset r t=0 l
  has du || { print -r -- "?"; return; }
  IFS=$NL
  for r in $RFULL; do
    IFS=$OIFS
    [ -e "$r" ] || continue
    l=$(du -sk "$r" 2>/dev/null)
    set -- $l
    case "$1" in *[!0-9]*|"") ;; *) t=$((t+$1)) ;; esac
  done
  IFS=$OIFS
  print -r -- "$t"
}

# do_backup DESTDIR LABEL
do_backup() {
  typeset d=$1 lab=$2 r need avail p
  NF=0; ND=0; NLK=0; NE=0; NW=0; NS=0; ENC=0
  need=$(need_kb); avail=$(usb_avail_kb)
  kv need_kb "$need"; kv avail_kb "$avail"
  if [ "$need" != "?" ] && [ "$avail" != "?" ]; then
    [ $((need + need / 10 + 1024)) -lt "$avail" ] || die "not enough USB space (need ${need}KB, free ${avail}KB)"
  fi
  mkdir -p "$d" || die "cannot create $d"
  : > "$d/index.tsv"
  IFS=$NL
  for r in $FULL; do
    IFS=$OIFS
    [ -L "$r" ] && print -r -- "@@WARN scope root is a link: $r -> $(resolve_root "$r") (backing up the real folder)"
  done
  IFS=$OIFS
  {
    print -r -- "label=$lab"
    print -r -- "created=$HUB_STAMP"
    print -r -- "node=$(uname -n 2>/dev/null)"
    print -r -- "tool=$HUB_VER"
    [ -n "$HUB_VINHASH" ] && print -r -- "vin_sha256=$HUB_VINHASH"
    [ -n "$HUB_FW" ] && print -r -- "firmware=$HUB_FW"
  } > "$d/manifest.txt"
  IFS=$NL
  for r in $RFULL; do
    IFS=$OIFS
    if [ -e "$r" ]; then
      print -r -- "@@STEP copy $r"
      walk "$r" "$d"
      print -r -- "root=$r" >> "$d/manifest.txt"
    else
      log "-- not present, skipped: $r"
      print -r -- "missing_root=$r" >> "$d/manifest.txt"
    fi
  done
  IFS=$OIFS
  print -r -- "@@STEP inventory"
  : > "$d/inventory.txt"
  IFS=$NL
  for r in $RINV; do
    IFS=$OIFS
    [ -e "$r" ] && find "$r" >> "$d/inventory.txt" 2>/dev/null
  done
  IFS=$OIFS
  print -r -- "@@STEP scan"
  : > "$d/pairing_candidates.txt"
  while IFS= read -r p; do
    in_list "$p" "$SCAN" || continue
    is_excl "$p" && continue
    case "$p" in
      *[Bb]luetooth*|*[Bb][Tt]_*|*_[Bb][Tt]*|*/[Bb][Tt]/*|*[Ii][Aa][Pp]*|*[Cc]ar[Pp]lay*|\
      *[Ww][Ll][Aa][Nn]*|*[Ww]i[Ff]i*|*[Ee]th[0-9]*|*[Pp]air*|*/conn/*|*/conn|*[Mm]ac[Aa]ddr*)
        print -r -- "$p" >> "$d/pairing_candidates.txt" ;;
    esac
  done < "$d/inventory.txt"
  ls -l /var/opt /fs/sda1/opt > "$d/top_folders.txt" 2>&1
  {
    print -r -- "files=$NF"
    print -r -- "dirs=$ND"
    print -r -- "links=$NLK"
    print -r -- "errors=$NE"
    print -r -- "warnings=$NW"
    print -r -- "skipped=$NS"
    print -r -- "complete=1"
  } >> "$d/manifest.txt"
  kv files "$NF"; kv dirs "$ND"; kv links "$NLK"
  kv errors "$NE"; kv warnings "$NW"; kv skipped "$NS"
}

uniq_dir() {
  typeset d=$1 n=2
  [ -e "$d" ] || { print -r -- "$d"; return; }
  while [ -e "${d}_$n" ]; do n=$((n+1)); done
  print -r -- "${d}_$n"
}

# apply_lines SRCDIR FILE  -> 0 ok / 1 failed  (APPLY_CONTINUE=1: keep going)
apply_lines() {
  typeset s=$1 f=$2 t m u g sz c st p bad=0 rc
  [ -f "$f" ] || return 0
  while IFS="$T" read -r t m u g sz c st p; do
    [ -n "$p" ] || continue
    rc=0
    case "$t" in
      d)
        if [ -L "$p" ]; then rm -f "$p"; fi
        [ -d "$p" ] || mkdir -p "$p" || rc=1 ;;
      f)
        if [ -L "$p" ]; then rm -f "$p"; fi
        if [ -d "$p" ]; then rc=1; log "!! is a directory: $p"; fi
        if [ $rc -eq 0 ]; then
          mkdir -p "${p%/*}" 2>/dev/null
          cp "$s/$st" "$p" || rc=1
        fi ;;
      l)
        if [ -d "$p" ] && [ ! -L "$p" ]; then rc=1; log "!! dir in place of link: $p"
        else rm -f "$p"; ln -s "$st" "$p" || rc=1; fi ;;
      *) continue ;;
    esac
    if [ $rc -eq 0 ] && [ "$t" != l ]; then
      chown "$u:$g" "$p" || rc=1
      chmod "$(mode2oct "$m")" "$p" || rc=1
    fi
    if [ $rc -eq 0 ]; then
      print -r -- "@@APPLIED $p"
    else
      print -r -- "@@FAIL $p"
      bad=1
      [ "$APPLY_CONTINUE" = 1 ] || break
    fi
  done < "$f"
  return $bad
}

# verify_lines SRCDIR FILE -> prints @@VFAIL, returns 1 if any
verify_lines() {
  typeset s=$1 f=$2 t m u g sz c st p bad=0 ct l tgt
  [ -f "$f" ] || return 0
  while IFS="$T" read -r t m u g sz c st p; do
    [ -n "$p" ] || continue
    if ! stat_p "$p"; then print -r -- "@@VFAIL missing $p"; bad=1; continue; fi
    ct=$ST; [ "$ct" = "-" ] && ct=f
    if [ "$ct" != "$t" ]; then print -r -- "@@VFAIL type $p"; bad=1; continue; fi
    if [ "$t" = l ]; then
      l=$(ls -ld "$p" 2>/dev/null); tgt=${l#* -> }
      [ "$tgt" = "$st" ] || { print -r -- "@@VFAIL link $p"; bad=1; }
      continue
    fi
    if [ "$(mode2oct "$SM")" != "$(mode2oct "$m")" ] || [ "$SU" != "$u" ] || [ "$SG" != "$g" ]; then
      print -r -- "@@VFAIL perm $p"; bad=1; continue
    fi
    if [ "$t" = f ]; then
      same_file "$p" "$s/$st" || { print -r -- "@@VFAIL data $p"; bad=1; }
    fi
  done < "$f"
  return $bad
}

# ---------- actions ----------
act_env() {
  kv node "$(uname -n 2>/dev/null)"
  kv usb "${USB:-none}"
  [ -n "$USB" ] && kv avail_kb "$(usb_avail_kb)"
  kv hash "$HASHM"
  kv compare "$CMPM"
  kv ls_n "$([ "$LSOPT" = -ldn ] && print 1 || print 0)"
  for c in find cp mkdir chmod chown rm ln du df cmp diff md5 sum cksum openssl pidin shutdown ifconfig; do
    if has $c; then kv "has_$c" 1; else kv "has_$c" 0; fi
  done
  for k in full pair exclude protect inventory scan; do
    case $k in
      full) L=$FULL ;; pair) L=$PAIR ;; exclude) L=$EXCL ;;
      protect) L=$PROT ;; inventory) L=$INV ;; scan) L=$SCAN ;;
    esac
    IFS=$NL
    for r in $L; do
      IFS=$OIFS
      if [ -L "$r" ]; then print -r -- "@@ROOT $k link $r -> $(resolve_root "$r")"
      elif [ -d "$r" ]; then print -r -- "@@ROOT $k dir $r"
      elif [ -e "$r" ]; then print -r -- "@@ROOT $k file $r"
      else print -r -- "@@ROOT $k missing $r"
      fi
    done
    IFS=$OIFS
  done
  has find || die "find command missing"
  print -r -- "@@RESULT OK"
}

act_size() {
  typeset r l
  IFS=$NL
  for r in $RFULL; do
    IFS=$OIFS
    [ -e "$r" ] || continue
    l=$(du -sk "$r" 2>/dev/null); set -- $l
    print -r -- "@@SIZE $1 $r"
  done
  IFS=$OIFS
  kv need_kb "$(need_kb)"
  kv avail_kb "$(usb_avail_kb)"
  print -r -- "@@RESULT OK"
}

act_list() {
  typeset d n k v label files errors warnings complete created vin fw
  set +f; set -- "$HB"/*; set -f
  for d in "$@"; do
    [ -d "$d" ] || continue
    n=${d##*/}
    case "$n" in _trash|status|.tmp*) continue ;; esac
    label="?"; files=0; errors=0; warnings=0; complete=0; created=""; vin=""; fw=""
    if [ -f "$d/manifest.txt" ]; then
      while IFS='=' read -r k v; do
        case "$k" in
          label) label=$v ;; files) files=$v ;; errors) errors=$v ;;
          warnings) warnings=$v ;; complete) complete=$v ;; created) created=$v ;; vin_sha256) vin=$v ;; firmware) fw=$v ;;
        esac
      done < "$d/manifest.txt"
    fi
    print -r -- "@@BK $n|$label|$files|$errors|$warnings|$complete|$vin|$fw"
  done
  set +f; set -- "$HB"/_trash/*; set -f
  for d in "$@"; do
    [ -d "$d" ] || continue
    files=0
    if [ -f "$d/manifest.txt" ]; then
      while IFS='=' read -r k v; do [ "$k" = files ] && files=$v; done < "$d/manifest.txt"
    fi
    print -r -- "@@TR ${d##*/}|$files"
  done
  print -r -- "@@RESULT OK"
}

act_backup() {
  typeset d
  d=$(uniq_dir "$HB/$HUB_STAMP")
  print -r -- "@@DIR ${d##*/}"
  do_backup "$d" "$HUB_ARG1"
  print -r -- "@@RESULT OK"
}

act_cat() {
  [ -f "$HB/$HUB_ARG1" ] || die "no such file: $HUB_ARG1"
  print -r -- "@@BEGIN $HUB_ARG2"
  cat "$HB/$HUB_ARG1"
  print -r -- "@@END $HUB_ARG2"
  print -r -- "@@RESULT OK"
}

act_preview() {
  typeset B="$HB/$HUB_ARG1" t m u g sz c st p code ct l tgt r n=0
  [ -f "$B/index.tsv" ] || die "backup has no index: $HUB_ARG1"
  print -r -- "@@BEGIN index"; cat "$B/index.tsv"; print -r -- "@@END index"
  print -r -- "@@BEGIN inv_backup"; cat "$B/inventory.txt" 2>/dev/null; print -r -- "@@END inv_backup"
  print -r -- "@@STEP compare"
  while IFS="$T" read -r t m u g sz c st p; do
    [ -n "$p" ] || continue
    is_excl "$p" && continue
    n=$((n+1)); [ $((n % 100)) -eq 0 ] && print -r -- "@@PROG $n compare"
    code=same
    if stat_p "$p"; then
      ct=$ST; [ "$ct" = "-" ] && ct=f
      if [ "$ct" != "$t" ]; then
        code=changed
      elif [ "$t" = l ]; then
        l=$(ls -ld "$p" 2>/dev/null); tgt=${l#* -> }
        [ "$tgt" = "$st" ] || code=changed
      else
        if [ "$(mode2oct "$SM")" != "$(mode2oct "$m")" ] || [ "$SU" != "$u" ] || [ "$SG" != "$g" ]; then
          code=perm
        fi
        if [ "$t" = f ]; then
          if [ "$SS" != "$sz" ]; then
            code=changed
          elif [ -f "$B/$st" ]; then
            same_file "$p" "$B/$st" || code=changed
          elif [ "$c" != "-" ]; then
            [ "$(sumf "$p")" = "$c" ] || code=changed
          fi
        fi
      fi
    else
      code=missing
    fi
    [ $code = same ] || print -r -- "@@ST $code $p"
  done < "$B/index.tsv"
  print -r -- "@@STEP inventory"
  : > "$HUB_TMP/inv_now.txt"
  IFS=$NL
  for r in $RINV; do
    IFS=$OIFS
    [ -e "$r" ] && find "$r" >> "$HUB_TMP/inv_now.txt" 2>/dev/null
  done
  IFS=$OIFS
  print -r -- "@@BEGIN inv_now"; cat "$HUB_TMP/inv_now.txt"; print -r -- "@@END inv_now"
  print -r -- "@@RESULT OK"
}

act_restore() {
  typeset B="$HB/$HUB_ARG1" PD TD p n0 rc
  [ -f "$B/index.tsv" ] || die "backup has no index: $HUB_ARG1"
  # 1) automatic pre-restore backup
  print -r -- "@@STEP pre"
  PD=$(uniq_dir "$HB/$HUB_ARG2")
  do_backup "$PD" pre_restore
  [ "$NE" -eq 0 ] || die "pre-restore backup had $NE errors - nothing changed"
  print -r -- "@@PRE ${PD##*/}"
  # 2) move files created after the backup into USB trash
  if [ -s "$HUB_TMP/trash.txt" ]; then
    print -r -- "@@STEP trash"
    mkdir -p "$HB/_trash" 2>/dev/null
    TD=$(uniq_dir "$HB/_trash/$HUB_ARG3")
    mkdir -p "$TD" || die "cannot create trash dir"
    print -r -- "@@TRASHDIR ${TD##*/}"
    : > "$TD/index.tsv"
    { print -r -- "label=trash"; print -r -- "created=$HUB_STAMP"; print -r -- "from_restore=$HUB_ARG1"; } > "$TD/manifest.txt"
    NF=0; ND=0; NLK=0; NE=0; NW=0; NS=0; ENC=0
    while IFS= read -r p; do
      [ -n "$p" ] || continue
      if [ ! -e "$p" ] && [ ! -L "$p" ]; then continue; fi
      n0=$NE
      walk "$p" "$TD"
      [ "$NE" -eq "$n0" ] || die "could not copy to trash: $p"
      rm -rf "$p" || die "could not remove: $p"
      print -r -- "@@TRASHED $p"
    done < "$HUB_TMP/trash.txt"
    { print -r -- "files=$NF"; print -r -- "complete=1"; } >> "$TD/manifest.txt"
  fi
  # 3) apply backup
  print -r -- "@@STEP apply"
  APPLY_CONTINUE=0
  apply_lines "$B" "$HUB_TMP/apply.tsv" || die "apply failed"
  # 4) verify
  print -r -- "@@STEP verify"
  verify_lines "$B" "$HUB_TMP/apply.tsv" || die "verify failed"
  print -r -- "@@RESULT OK"
}

act_rollback() {
  typeset P="$HB/$HUB_ARG1" p bad=0
  print -r -- "@@STEP rollback"
  if [ -s "$HUB_TMP/remove.txt" ]; then
    while IFS= read -r p; do
      [ -n "$p" ] || continue
      rm -rf "$p" && print -r -- "@@REMOVED $p"
    done < "$HUB_TMP/remove.txt"
  fi
  APPLY_CONTINUE=1
  if [ -s "$HUB_TMP/apply.tsv" ]; then
    apply_lines "$P" "$HUB_TMP/apply.tsv" || bad=1
  fi
  if [ -n "$HUB_ARG2" ] && [ -f "$HB/_trash/$HUB_ARG2/index.tsv" ]; then
    print -r -- "@@STEP untrash"
    apply_lines "$HB/_trash/$HUB_ARG2" "$HB/_trash/$HUB_ARG2/index.tsv" || bad=1
  fi
  [ $bad -eq 0 ] || die "rollback finished with failures"
  print -r -- "@@RESULT OK"
}

act_status() {
  typeset R d p l h
  mkdir -p "$HB/status"
  R="$HB/status/status_$HUB_STAMP.txt"
  {
    print -r -- "=== HU status $HUB_STAMP (tool $HUB_VER, compare=$CMPM, hash=$HASHM) ==="
    print -r -- "--- uname"; uname -a 2>&1
    print -r -- "--- usb"; print -r -- "$USB"; df -k "$USB" 2>&1
    print -r -- "--- /var/opt"; ls -ld /var/opt 2>&1
    print -r -- "--- /fs/sda1/opt/conn"; ls -l /fs/sda1/opt/conn 2>&1
    print -r -- "--- /fs/sda1/opt/conn/carplay"; ls -l /fs/sda1/opt/conn/carplay 2>&1
    print -r -- "--- /fs/sda1/opt/conn/teleservices"; ls -l /fs/sda1/opt/conn/teleservices 2>&1
    print -r -- "--- macaddr.txt"; cat /fs/sda1/opt/conn/macaddr.txt 2>&1; print
    print -r -- "--- bdaddr.txt"; cat /fs/sda1/opt/conn/bdaddr.txt 2>&1; print
    print -r -- "--- ResetBasicState.dat"; cat /fs/sda1/opt/conn/ResetBasicState.dat 2>&1; print
    print -r -- "--- persistence"
    for d in /fs/sda1/opt/sys/persistence/early /fs/sda1/opt/sys/persistence/normal; do ls -l "$d" 2>&1; done
    print -r -- "--- pers_NBTCarHU files"
    find /fs/sda1/opt /var 2>/dev/null > "$HUB_TMP/pf.txt"
    while IFS= read -r p; do
      case "$p" in
        */pers_NBTCarHU*)
          [ -L "$p" ] && continue
          h=$(sumf "$p")
          print -r -- "@@SWT|$p|$(size_of "$p")|$h" ;;
      esac
    done < "$HUB_TMP/pf.txt"
    print -r -- "--- network"; ifconfig -a 2>&1
    print -r -- "--- processes"; pidin -f an 2>&1 || pidin 2>&1
  } > "$R" 2>&1
  print -r -- "@@BEGIN report"; cat "$R"; print -r -- "@@END report"
  print -r -- "@@REPORT status/${R##*/}"
  print -r -- "@@RESULT OK"
}

act_emptytrash() {
  [ -d "$HB/_trash" ] || { print -r -- "@@RESULT OK"; return; }
  rm -rf "$HB/_trash" || die "could not remove trash"
  print -r -- "@@RESULT OK"
}

act_reboot() {
  [ -n "$HUB_ARG1" ] || die "no reboot command configured"
  print -r -- "@@RESULT OK"
  eval "$HUB_ARG1"
}

hub_main() {
  read_scope
  RFULL=$(real_roots "$FULL")
  RINV=$(real_roots "$INV")
  case "$HUB_ACTION" in
    env) act_env ;;
    size) act_size ;;
    list) act_list ;;
    backup) act_backup ;;
    cat) act_cat ;;
    preview) act_preview ;;
    restore) act_restore ;;
    rollback) act_rollback ;;
    status) act_status ;;
    emptytrash) act_emptytrash ;;
    reboot) act_reboot ;;
    *) die "unknown action: $HUB_ACTION" ;;
  esac
}
