#!/usr/bin/env bash
# make_film.sh – films the window at work and takes its pictures, on a screen
# nobody sees: for the README and the website.
#
# Usage: scripts/make_film.sh shoot <build folder> <recording.mp4> <folder>
#            into <folder>, with Xvfb, openbox, xdotool, ImageMagick, ffmpeg, on
#            a computer with NVIDIA DeepStream
#        scripts/make_film.sh cut <folder>            out of it, into docs/media
#
# The recording is one that may be published, 4:3, with something that moves.
# people.mp4 and limits.mp4 are not made here. The first shows
# examples/people-counter; the second is a check of DeepStream's own detector
# (gps-model --sample) with nvdsanalytics behind it and no nvtracker between.
#
# Where it clicks is counted in pixels of a 1280x800 window. When the window
# has changed, look at the film before you commit it.
# SPDX-License-Identifier: MIT
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
size=1440x900    # of the screen and the pictures
filmed=1280x800
display=:97

shoot() {
  recording=$(realpath "$2")
  mkdir -p "$3"
  shots=$(cd "$3" && pwd)
  bin=$(cd "$1" && pwd)/bin
  work=$(mktemp -d)
  export DISPLAY=$display QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1
  export GPS_USER_DIR=$work/user PATH=$bin:$PATH
  trap end EXIT
  Xvfb "$display" -screen 0 "${size}x24" +extension GLX >"$work/x.log" 2>&1 &
  started+=($!)
  sleep 1
  desktop
  HOME=$work openbox --config-file "$work/rc.xml" >"$work/openbox.log" 2>&1 &
  started+=($!)
  film
  local task
  for task in "import $root/examples/people-counter/visionevents" \
      "build visionevents" "install visionevents"; do
    # shellcheck disable=SC2086 # a command and what it is about
    gps-element $task >/dev/null
  done
  pictures light
  pictures dark
}

started=()
end() {
  for pid in "${started[@]}"; do kill "$pid" 2>/dev/null || true; done
  wait 2>/dev/null || true
  rm -rf "$work"
}
# Plain frames round the windows, and the sink's where nothing is behind it.
desktop() {
  mkdir -p "$work/.themes/Plain/openbox-3"
  cat >"$work/.themes/Plain/openbox-3/themerc" <<'END'
border.width: 1
border.color: #c4c9d1
padding.width: 6
padding.height: 5
window.handle.width: 0
window.client.padding.width: 0
window.label.text.justify: center
*.title.bg: flat solid
*.title.bg.color: #eceef2
*.label.bg: parentrelative
*.button.*.bg: parentrelative
window.*.label.text.color: #181a1f
window.*.button.*.image.color: #575c66
window.*.title.separator.color: #dee1e6
END
  cat >"$work/rc.xml" <<'END'
<openbox_config xmlns="http://openbox.org/3.4/rc">
  <theme><name>Plain</name><titleLayout>LC</titleLayout></theme>
  <applications>
    <application title="GstPipeStudio">
      <position force="yes"><x>308</x><y>56</y></position>
    </application>
  </applications>
</openbox_config>
END
}

window() {  # <light|dark> <width>x<height> [<file> …]
  local theme=$1 wide=$2
  shift 2
  mkdir -p "$GPS_USER_DIR/config"
  printf '[General]\ntheme=%s\n' "$theme" >"$GPS_USER_DIR/config/settings.ini"
  gstpipestudio "$@" >"$work/window.log" 2>&1 &
  app=$!
  started+=("$app")
  local id=
  for _ in $(seq 100); do
    id=$(xdotool search --onlyvisible --name GstPipeStudio 2>/dev/null | tail -1) || true
    [ -n "$id" ] && break
    sleep 0.1
  done
  sleep 1  # until it has its own size and place
  xdotool windowmove "$id" 0 0 windowsize "$id" "${wide%x*}" "${wide#*x}"
  sleep 2
}
close() {
  kill "$app"
  wait "$app" 2>/dev/null || true
}
glide() {  # <x> <y>: the mouse goes there as a hand does
  local x y steps=14 i
  eval "$(xdotool getmouselocation --shell | grep -E '^[XY]=')"
  for i in $(seq "$steps"); do
    x=$((X + ($1 - X) * i / steps)) y=$((Y + ($2 - Y) * i / steps))
    xdotool mousemove "$x" "$y"
    sleep 0.02
  done
}
click() { glide "$1" "$2"; sleep 0.25; xdotool click 1; }
shot() { import -window root "$shots/$1.png"; }

# A decoder's pictures are in the graphics card, and the next element cannot take
# them there: found, mended with one click, played.
film() {
  ffmpeg -loglevel error -y -i "$recording" -vf scale=960:720 -c:v libx264 \
    -preset veryfast -g 25 "$work/film.mp4"
  gps-import --output "$work/lab.conf" "filesrc location=$work/film.mp4 ! qtdemux ! h264parse ! nvv4l2decoder ! ximagesink" >/dev/null
  window light "$filmed" "$work/lab.conf"
  xdotool mousemove 640 500
  ffmpeg -loglevel error -y -f x11grab -framerate 25 -video_size "$filmed" \
    -i "$display" -c:v libx264 -preset ultrafast -crf 12 -pix_fmt yuv420p \
    "$shots/mend.mp4" &
  local camera=$!
  started+=("$camera")
  sleep 1.6
  click 1003 24     # Check
  sleep 3.6         # the refused link, in red
  click 1153 566    # what mends it
  sleep 3.4
  click 1097 24     # Run
  sleep 9
  kill -INT "$camera"
  wait "$camera" || true
  close
  rm -rf "$GPS_USER_DIR"  # what was not saved would be there again
}

# What a program can do with a pipeline, beside its class.
pictures() {  # <light|dark>
  window "$1" "$size" "$root/examples/people-counter/people-counter.conf"
  sleep 3
  click 24 74       # the elements' list goes
  click 215 882     # Code
  sleep 2.5
  xdotool mousemove 740 626 mousedown 1
  glide 740 410     # more room for it
  xdotool mouseup 1 mousemove 900 700
  xdotool click --repeat 20 --delay 30 5
  xdotool mousemove 1300 60
  sleep 0.6
  shot "window-$1"
  close
}

cut() {
  local media=$root/docs/media
  ffmpeg -loglevel error -y -ss 0.8 -t 16.5 -i "$1/mend.mp4" -c:v libx264 \
    -preset veryslow -crf 25 -pix_fmt yuv420p -movflags +faststart \
    "$media/mend.mp4"
  # What stands there until it plays: the refused link.
  ffmpeg -loglevel error -y -ss 5.4 -i "$1/mend.mp4" -frames:v 1 \
    -c:v libwebp -quality 86 "$media/mend.webp"
  local theme
  for theme in light dark; do
    ffmpeg -loglevel error -y -i "$1/window-$theme.png" -c:v libwebp \
      -quality 88 "$media/window-$theme.webp"
  done
  # For the software centres, which want this kind.
  cp "$1/window-light.png" "$media/window.png"
  # For the README, where no film plays by itself.
  ffmpeg -loglevel error -y -i "$media/people.mp4" \
    -vf "fps=8,scale=880:-1:flags=lanczos" -c:v libwebp_anim -loop 0 \
    -quality 58 -compression_level 6 "$media/people-film.webp"
  ls -l "$media"
}

case "${1:-}" in
  shoot) shoot "$2" "$3" "$4" ;;
  cut) cut "$2" ;;
  *) sed -n '2,18s/^# \{0,1\}//p' "$0"; exit 2 ;;
esac
