import os
from pathlib import Path
import select
import shutil
import subprocess
import sys
import tempfile
import time


def wait_for(predicate, message):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        result = predicate()
        if result:
            return result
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


def main():
    if any(shutil.which(tool) is None for tool in ("Xvfb", "xdotool", "xterm", "xprop")):
        print("SKIP: icon preview test needs Xvfb, xdotool, xterm and xprop")
        return 77
    wmaker = Path(sys.argv[1]).resolve()
    server = manager = client = None
    with tempfile.TemporaryDirectory(prefix="wmaker-preview-") as directory:
        root = Path(directory)
        (root / "Defaults").mkdir()
        defaults = root / "Defaults" / "WindowMaker"
        composite = "NO" if os.environ.get("WM_TEST_NO_COMPOSITE") else "YES"
        defaults.write_text(f"{{ IconSize = 64; NoAnimations = YES; CompositeWindowPreviews = {composite}; }}")
        try:
            server = subprocess.Popen(
                ["Xvfb", "-displayfd", "1", "-screen", "0", "800x600x24", "-nolisten", "tcp"],
                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            assert select.select([server.stdout], [], [], 10)[0], "Xvfb did not start"
            display = server.stdout.readline().strip()
            assert display.isdigit()
            env = dict(os.environ, HOME=directory, WMAKER_USER_ROOT=directory, DISPLAY=f":{display}")

            def run(*args):
                return subprocess.run(args, env=env, capture_output=True, text=True, timeout=10)

            def visible():
                ids = run("xdotool", "search", "--onlyvisible", "--name", "").stdout.splitlines()
                windows = {}
                for window in ids:
                    result = run("xdotool", "getwindowgeometry", "--shell", window)
                    if result.returncode == 0:
                        geom = dict(line.split("=", 1) for line in result.stdout.splitlines())
                        windows[window] = tuple(int(geom[k]) for k in ("X", "Y", "WIDTH", "HEIGHT"))
                return windows

            def hover(x, y):
                result = run("xdotool", "mousemove", str(x), str(y))
                assert result.returncode == 0, result.stderr

            def new_popup(before):
                candidates = {key: value for key, value in visible().items() if key not in before}
                return next(((key, g) for key, g in candidates.items() if g[2] >= 100 and g[3] >= 70), None)

            def preview_width(size, client_geometry):
                width, height = client_geometry[2:]
                factor = min(1.0, size / width, (size * 3 // 4) / height)
                return max(96, int(width * factor + 0.5)) + 12

            def set_size(size):
                defaults.write_text(f"{{ IconSize = 64; NoAnimations = YES; IconPreviewSize = {size}; "
                                    f"CompositeWindowPreviews = {composite}; }}")
                time.sleep(1.1)
                hover(10, 10)
                time.sleep(0.3)

            def check_preview(x, y, size, client_geometry):
                before = visible()
                hover(x, y)
                popup_id, geometry = wait_for(lambda: new_popup(before), "preview missing")
                assert geometry[2] == preview_width(size, client_geometry), geometry
                return popup_id, geometry

            with (root / "wmaker.log").open("w+") as log:
                manager = subprocess.Popen(
                    [str(wmaker), "--for-real", "--no-autolaunch", "--dont-restore", "--no-clip", "--no-drawer"],
                    env=env, stdout=log, stderr=log)
                wait_for(lambda: "window id" in run("xprop", "-root", "_NET_SUPPORTING_WM_CHECK").stdout,
                         "window manager did not start")
                client = subprocess.Popen(["xterm", "-name", "preview-test", "-geometry", "80x30"],
                                          env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                client_id = wait_for(lambda: run("xdotool", "search", "--onlyvisible", "--name", "preview-test")
                                     .stdout.strip(), "client did not start").splitlines()[0]

                def icon():
                    return next((g for g in visible().values() if g[2:] == (64, 64) and g[0] < 100), None)

                x, y, _, _ = wait_for(icon, "application icon did not appear")
                client_geometry = visible()[client_id]
                before = visible()
                hover(x + 32, y + 32)
                popup_id, geometry = wait_for(lambda: new_popup(before), "default application preview missing")
                assert geometry[2] == preview_width(240, client_geometry), geometry
                hover(10, 10)
                wait_for(lambda: popup_id not in visible(), "preview did not close")

                # Dock the application and exercise live preference changes.
                drag = run("xdotool", "mousemove", str(x + 32), str(y + 32), "mousedown", "1",
                           "sleep", "0.2", "mousemove", "768", "96", "sleep", "0.4", "mouseup", "1")
                assert drag.returncode == 0, drag.stderr
                wait_for(lambda: any(g[:2] == (736, 64) and g[2:] == (64, 64)
                                     for g in visible().values()), "docked icon did not appear")
                for configured, expected in ((128, 128), (320, 320), (1, 64), (1000, 512)):
                    set_size(configured)
                    popup_id, _ = check_preview(768, 96, expected, client_geometry)
                    hover(10, 10)
                    wait_for(lambda: popup_id not in visible(), "preview did not close")
                set_size(0)
                before = visible()
                hover(768, 96)
                time.sleep(1)
                assert not new_popup(before), "disabled dock preview appeared"

                # Minimize and hover the resulting miniwindow icon.
                before = visible()
                assert run("xdotool", "windowminimize", client_id).returncode == 0
                mini = wait_for(lambda: next((g for key, g in visible().items()
                                              if key not in before and g[2:] == (64, 64)), None),
                                "miniwindow icon did not appear")
                before = visible()
                hover(mini[0] + 32, mini[1] + 32)
                time.sleep(1)
                assert not new_popup(before), "disabled miniwindow preview appeared"
                set_size(320)
                popup_id, geometry = check_preview(mini[0] + 32, mini[1] + 32, 320, client_geometry)
                assert run("xdotool", "mousemove", str(geometry[0] + geometry[2] // 2),
                           str(geometry[1] + geometry[3] // 2), "click", "1").returncode == 0
                wait_for(lambda: client_id in visible(), "click did not restore the window")
                print(f"PASS: application, dock and miniwindow previews, sizes, disabling and activation "
                      f"(Composite {composite})")
        finally:
            stop(client)
            stop(manager)
            stop(server)
    return 0


if __name__ == "__main__":
    sys.exit(main())
