import os
from pathlib import Path
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time


def wait_for(predicate, message):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        value = predicate()
        if value:
            return value
        time.sleep(0.05)
    raise AssertionError(message)


def stop(process):
    if process and process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def xpm(path, color, transparent=False):
    rows = ([' ' * 16] + [' ' + '.' * 14 + ' '] * 14 + [' ' * 16]
            if transparent else ['.' * 16] * 16)
    colors = '"16 16 2 1",\n"  c None",\n' if transparent else '"16 16 1 1",\n'
    path.write_text('/* XPM */\nstatic char *icon[] = {\n' + colors +
                    '". c ' + color + '",\n' +
                    ',\n'.join('"' + row + '"' for row in rows) + '\n};\n')


def main():
    if any(shutil.which(tool) is None for tool in ("Xvfb", "xdotool", "xmessage", "xprop", "import")):
        print("SKIP: icon chooser needs Xvfb, xdotool, xmessage, xprop and import")
        return 77
    wmaker = str(Path(sys.argv[1]).resolve())
    config = (Path(wmaker).parent.parent / "config.h").read_text()
    if not all(re.search(r"^#define " + option + r" 1$", config, re.MULTILINE)
               for option in ("HAVE_GIO", "USE_XPM")):
        print("SKIP: icon chooser theme test needs GIO and XPM")
        return 77
    server = manager = client = None
    with tempfile.TemporaryDirectory(prefix="wmaker-icon-chooser-") as directory:
        root = Path(directory)
        defaults = root / "Defaults"
        defaults.mkdir()
        manual = root / "manual"
        manual.mkdir()
        xpm(manual / "manual-needle.xpm", "#ff0000")
        (manual / "invalid-image.xpm").write_text("not an image\n")
        theme = root / "data" / "icons" / "TestTheme"
        apps = theme / "16" / "apps"
        places = theme / "16" / "places"
        apps.mkdir(parents=True)
        places.mkdir(parents=True)
        extra_categories = ("Actions", "Devices", "Status", "Categories", "Emblems", "MimeTypes")
        for category in extra_categories:
            (theme / "16" / category).mkdir()
        (theme / "index.theme").write_text(
            "[Icon Theme]\nName=TestTheme\nDirectories=16/apps,16/places," +
            ",".join("16/" + category for category in extra_categories) + "\n"
            "[16/apps]\nSize=16\nType=Fixed\nContext=Applications\n"
            "[16/places]\nSize=16\nType=Fixed\nContext=Places\n" +
            "".join(f"[16/{category}]\nSize=16\nType=Fixed\nContext={category}\n"
                    for category in extra_categories))
        xpm(apps / "app-needle.xpm", "#00ff00")
        xpm(places / "place-needle.xpm", "#0000ff", transparent=True)
        gtk = root / "config" / "gtk-4.0"
        gtk.mkdir(parents=True)
        (gtk / "settings.ini").write_text("[Settings]\ngtk-icon-theme-name=TestTheme\n")
        (defaults / "WindowMaker").write_text(
            f'{{ IconSize = 64; NoAnimations = YES; IconPath = ("{manual}"); }}')
        env = dict(os.environ, HOME=directory, WMAKER_USER_ROOT=directory,
                   XDG_DATA_HOME=str(root / "data"), XDG_DATA_DIRS=str(root / "empty"),
                   XDG_CONFIG_HOME=str(root / "config"), XDG_CACHE_HOME=str(root / "cache"))
        try:
            server = subprocess.Popen(
                ["Xvfb", "-displayfd", "1", "-screen", "0", "1024x768x24", "-nolisten", "tcp"],
                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            assert select.select([server.stdout], [], [], 10)[0]
            env["DISPLAY"] = ":" + server.stdout.readline().strip()

            def run(*args):
                return subprocess.run(args, env=env, capture_output=True, text=True, timeout=10)

            def visible():
                ids = run("xdotool", "search", "--onlyvisible", "--name", "").stdout.splitlines()
                windows = {}
                for window in ids:
                    geometry = run("xdotool", "getwindowgeometry", "--shell", window)
                    if geometry.returncode == 0:
                        fields = dict(line.split("=", 1) for line in geometry.stdout.splitlines())
                        windows[window] = tuple(int(fields[k]) for k in ("X", "Y", "WIDTH", "HEIGHT"))
                return windows

            def chooser_geometry():
                candidates = [g for g in visible().values()
                              if 700 <= g[2] < 1024 and 400 <= g[3] < 768]
                return min(candidates, key=lambda g: g[1]) if candidates else None

            def capture():
                return subprocess.run(["import", "-window", "root", "-depth", "8", "rgb:-"],
                                      env=env, capture_output=True, timeout=10, check=True).stdout

            def colors(chooser):
                image = capture()
                x, y = chooser[0] + 308, chooser[1] + 102
                pixels = b"".join(image[(row * 1024 + x) * 3:(row * 1024 + x + 435) * 3]
                                  for row in range(y, y + 55))
                return {color for color in (b"\xff\x00\x00", b"\x00\xff\x00", b"\x00\x00\xff", b"\xff\xff\x00")
                        if sum(pixels[i:i + 3] == color for i in range(0, len(pixels), 3)) >= 100}

            def transparent_margin(chooser):
                image = capture()
                x, y = chooser[0] + 308, chooser[1] + 102
                blue = [(column, row) for row in range(y, y + 55) for column in range(x, x + 435)
                        if image[(row * 1024 + column) * 3:(row * 1024 + column + 1) * 3] == b"\x00\x00\xff"]
                if not blue:
                    return False
                left, top = min(p[0] for p in blue), min(p[1] for p in blue)
                offset = ((top - 1) * 1024 + left - 1) * 3
                return image[offset:offset + 3] == b"\xae\xaa\xae"

            def blue_is_selected(chooser):
                image = capture()
                x, y = chooser[0] + 308, chooser[1] + 102
                blue = [(column, row) for row in range(y, y + 55) for column in range(x, x + 435)
                        if image[(row * 1024 + column) * 3:(row * 1024 + column + 1) * 3] == b"\x00\x00\xff"]
                if not blue:
                    return False
                left, top = min(p[0] for p in blue), min(p[1] for p in blue)
                offset = (top * 1024 + left - 5) * 3
                return image[offset:offset + 3] == b"\xff\xff\xff"

            def first_tile_selected(chooser):
                image = capture()
                offset = ((chooser[1] + 110) * 1024 + chooser[0] + 325) * 3
                return image[offset:offset + 3] == b"\xff\xff\xff"

            def open_chooser():
                run("xdotool", "mousemove", "250", "250", "mousedown", "3", "sleep", "0.3",
                    "mousemove", "250", "330", "sleep", "0.2", "mouseup", "3")
                return wait_for(chooser_geometry, "icon chooser did not open")

            def search(chooser, text):
                run("xdotool", "mousemove", str(chooser[0] + 120), str(chooser[1] + 50),
                    "sleep", "0.2", "click", "1", "sleep", "0.2")
                run("xdotool", "type", "--clearmodifiers", text)

            with (root / "wmaker.log").open("w+") as log:
                manager = subprocess.Popen([wmaker, "--for-real", "--no-autolaunch", "--dont-restore",
                                            "--no-dock", "--no-clip", "--no-drawer"],
                                           env=env, stdout=log, stderr=log)
                wait_for(lambda: "window id" in run("xprop", "-root", "_NET_SUPPORTING_WM_CHECK").stdout,
                         "manager did not start")
                client = subprocess.Popen(["xmessage", "-name", "chooser-test", "hello"], env=env,
                                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                wait_for(lambda: run("xdotool", "search", "--onlyvisible", "--name", "chooser-test").returncode == 0,
                         "test client missing")
                time.sleep(0.5)
                icon = wait_for(lambda: next((g for g in visible().values()
                                              if g[2:] == (64, 64) and g[0] < 100), None),
                                "application icon missing")
                run("xdotool", "mousemove", str(icon[0] + 32), str(icon[1] + 32),
                    "mousedown", "1", "sleep", "0.3", "mousemove", "250", "250", "sleep", "0.3", "mouseup", "1")
                time.sleep(0.3)
                chooser = open_chooser()
                assert manager.poll() is None
                search(chooser, "needle")
                all_colors = {b"\xff\x00\x00", b"\x00\xff\x00", b"\x00\x00\xff"}
                wait_for(lambda: colors(chooser) == all_colors, "not all icon previews appeared")
                run("xdotool", "mousemove", str(chooser[0] + 42), str(chooser[1] + 314),
                    "sleep", "0.2", "click", "1")
                wait_for(lambda: colors(chooser) == all_colors - {b"\x00\xff\x00"},
                         "disabling Applications did not filter the preview")
                run("xdotool", "key", "Down")
                time.sleep(0.2)
                assert colors(chooser) == all_colors - {b"\x00\xff\x00"}
                run("xdotool", "key", "space")
                wait_for(lambda: colors(chooser) == {b"\xff\x00\x00"}, "space did not disable Places")
                run("xdotool", "key", "space")
                wait_for(lambda: colors(chooser) == all_colors - {b"\x00\xff\x00"},
                         "space did not re-enable Places")
                run("xdotool", "key", *(["Down"] * len(extra_categories)))
                run("xdotool", "key", *(["Up"] * len(extra_categories)))
                run("xdotool", "key", "space")
                wait_for(lambda: colors(chooser) == {b"\xff\x00\x00"},
                         "scrolled category checkbox lost keyboard focus")
                run("xdotool", "key", "space")
                wait_for(lambda: colors(chooser) == all_colors - {b"\x00\xff\x00"},
                         "scrolled category checkbox did not toggle back")
                run("xdotool", "mousemove", str(chooser[0] + 120), str(chooser[1] + 50),
                    "sleep", "0.2", "click", "1", "sleep", "0.2", "key", "End",
                    "BackSpace", "BackSpace", "BackSpace", "BackSpace", "BackSpace", "BackSpace")
                run("xdotool", "type", "--clearmodifiers", "place")
                wait_for(lambda: colors(chooser) == {b"\x00\x00\xff"}, "name search did not filter previews")
                assert transparent_margin(chooser), "transparent thumbnail was drawn opaque"
                run("xdotool", "key", "Down", "Escape")
                wait_for(lambda: not chooser_geometry(), "icon chooser did not close")
                assert manager.poll() is None
                xpm(manual / "manual-needle.xpm", "#ffff00")
                chooser = open_chooser()
                search(chooser, "needle")
                wait_for(lambda: colors(chooser) == {b"\xff\xff\x00", b"\x00\xff\x00", b"\x00\x00\xff"},
                         "reopened chooser did not refresh the changed thumbnail")
                run("xdotool", "key", "Down", "sleep", "0.3")
                run("xdotool", "type", "--clearmodifiers", "pl")
                wait_for(lambda: blue_is_selected(chooser), "typing a prefix did not select the icon")
                run("xdotool", "key", "Return")
                wait_for(lambda: not chooser_geometry(), "selected icon was not accepted")
                attributes = defaults / "WMWindowAttributes"
                wait_for(lambda: attributes.exists() and "place-needle" in attributes.read_text(),
                         "selected theme icon name was not saved")
                assert str(places) not in attributes.read_text()
                chooser = open_chooser()
                search(chooser, "place")
                wait_for(lambda: colors(chooser) == {b"\x00\x00\xff"}, "theme icon search failed")
                run("xdotool", "mousemove", str(chooser[0] + 360), str(chooser[1] + 130),
                    "sleep", "0.2", "click", "1", "sleep", "0.2", "key", "Return")
                wait_for(lambda: not chooser_geometry(), "mouse-selected icon was not accepted")
                chooser = open_chooser()
                search(chooser, "invalid-image")
                run("xdotool", "sleep", "0.5", "key", "Down")
                wait_for(lambda: first_tile_selected(chooser), "invalid image was not selected")
                run("xdotool", "key", "Return")
                time.sleep(0.3)
                assert chooser_geometry(), "invalid image was accepted"
                run("xdotool", "key", "Escape")
                wait_for(lambda: not chooser_geometry(), "invalid-image chooser did not close")
                assert manager.poll() is None
        finally:
            stop(client)
            stop(manager)
            stop(server)
    print("PASS: searchable icon chooser previews")
    return 0


if __name__ == "__main__":
    sys.exit(main())
