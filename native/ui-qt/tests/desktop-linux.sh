#!/usr/bin/env bash
# Run as a disposable user with an isolated D-Bus, installed prefix and no network.
set -euo pipefail
installed=$(realpath "$1")
prefix=$(mktemp -d)
cp -R "$installed/." "$prefix/"
export QT_QPA_PLATFORM=offscreen FREESCP_KEYCHAIN=off FREESCP_LANGUAGE=en_US
export PATH="$prefix/bin:$PATH" XDG_DATA_DIRS="$prefix/share:/usr/share"
entry="$prefix/share/applications/FreeSCP.desktop"
desktop-file-validate "$entry"
test -s "$prefix/share/pixmaps/freescp.png"
cat >kde.cpp <<'CPP'
#include <QCoreApplication>
#include <KService>
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  const auto s=KService::serviceByDesktopName("FreeSCP");
  return !s || s->name()!="FreeSCP" || s->icon()!="freescp" || s->noDisplay() ||
      s->exec()!="winscp-qt --desktop-open %F";
}
CPP
clang++ -fPIC kde.cpp -o menu -I/usr/include/KF5/KService -I/usr/include/KF5/KCoreAddons -I/usr/include/KF5/KConfigCore -I/usr/include/KF5 $(pkg-config --cflags --libs Qt5Core) -lKF5Service
for desktop in GNOME KDE; do
  export HOME="$(mktemp -d)" XDG_CURRENT_DESKTOP=$desktop
  mkdir -p "$HOME/.config"
  echo -e '[Default Applications]\ninode/directory=foreign.desktop;' >"$HOME/.config/mimeapps.list"
  if [ "$desktop" = GNOME ]; then
    export XDG_MENU_PREFIX=gnome-
    python3 - <<'PY'
import gi
gi.require_version("GMenu","3.0")
from gi.repository import GMenu
tree=GMenu.Tree.new("gnome-applications.menu",GMenu.TreeFlags.NONE)
tree.load_sync()
app=tree.get_entry_by_id("FreeSCP.desktop").get_app_info()
assert app.get_name()=="FreeSCP" and app.get_icon().to_string()=="freescp"
PY
  else
    export XDG_MENU_PREFIX=kf5-
    kbuildsycoca5 --noincremental
    ./menu
  fi
  dir="$HOME/Test ä # % &"
  mkdir "$dir"
  touch "$dir/α" "$dir/-b" "$dir/denied"
  chmod 000 "$dir/denied"
  export WINSCP_UITEST=desktop-test
  if [ "$desktop" = GNOME ]; then
    gio launch "$entry" "$dir" 2>result
  else
    winscp-qt --desktop-open "$dir/α" "$dir/-b" "$dir/α" 2>result &
  fi
  for i in {1..80}; do
    gdbus introspect --session --dest io.github.anli_xsigns.FreeSCP --object-path /Files >/dev/null 2>&1 && break
    sleep .1
  done
  if [ "$desktop" = GNOME ]; then
    winscp-qt --desktop-open "$dir/α" "$dir/-b" "$dir/α"
  else
    winscp-qt --desktop-open "$dir"
  fi
  winscp-qt --desktop-open "$dir/denied"
  for i in {1..140}; do
    grep -q 'PASS desktop' result && break
    sleep .1
  done
  grep 'PASS desktop' result || { tail result; exit 1; }
  grep -q foreign.desktop "$HOME/.config/mimeapps.list"
  echo "$HOME" >>homes
  echo "$desktop passed"
  sleep .5
done
while read -r home; do
  find "$home/.config" -type f -exec sha256sum {} + >>checksums
done <homes
unlink "$prefix/bin/winscp-qt"
unlink "$entry"
unlink "$prefix/share/pixmaps/freescp.png"
sha256sum --check --quiet checksums
echo "PASS removal preserves both profiles and defaults"
