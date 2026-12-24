"""Real UE 5.9 PIE input, signed HTTP updates and an offline restart in an isolated user directory."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import threading
import time

import livepatch as lp
from preview_server import Catalog, Publication, listen, locations, STAR, REUSE, RESET


class TestFeed(Publication):
    damage = False

    def response(self, path):
        status, kind, data, current = super().response(path)
        if self.damage and status == 200 and kind == "image/png":
            data = data[:-1] + bytes([data[-1] ^ 1])
        return status, kind, data, current


def run_editor(engine: Path, root: Path, feed: TestFeed | None):
    folder = root / ("Online" if feed else "Offline")
    folder.mkdir()
    scenario = "ElyGambit.Integration.Updates.Starfall"
    args = [str(engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"), str(lp.ROOT / "ElyGambit.uproject"),
            "-unattended", "-NoEOS", "-DisablePlugins=Fab", "-ini:Engine:[SystemSettings]:HomeScreen.EnableHomeScreen=0",
            "-NoSplash", "-NoLiveCoding", "-ModelContextProtocolPort=8019", "-nop4", "-RenderOffscreen",
            "-d3d12", "-windowed", "-ResX=1920", "-ResY=1080", "-culture=en", "-EGBalanceSeed=110500",
            "-EGTitlePreview", f"-UserDir={root / 'Profile'}", f"-EGContractOutput={folder}",
            "-LogCmds=LogAutomationTest Log", f"-ExecCmds=Automation RunTests {scenario}",
            "-TestExit=Automation Test Queue Empty", f"-ReportExportPath={folder / 'Automation'}",
            f"-abslog={folder / 'automation.log'}"]
    if not feed:
        args.append("-EGTestOffline")
    checkpoints = iter([("broken", STAR), ("repair", None), ("reuse", REUSE), ("restore", RESET), ("again", STAR)])
    checkpoint = next(checkpoints)
    results = []
    start = time.monotonic()
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    with (folder / "console.log").open("w") as log:
        editor = subprocess.Popen(args, cwd=lp.ROOT, stdout=log, stderr=subprocess.STDOUT, startupinfo=si,
                                  creationflags=subprocess.CREATE_NO_WINDOW)
        (folder / "pid.txt").write_text(str(editor.pid))
        while editor.poll() is None:
            if feed and checkpoint and (folder / (checkpoint[0] + ".ready")).exists():
                name, mode = checkpoint
                if name == "repair":
                    feed.damage = False
                else:
                    with feed.lock:
                        results.append(dict(vars(feed.traffic)))
                    feed.damage = name == "broken"
                    feed.publish(mode)
                print(f"{name}: r{feed.current.revision}", flush=True)
                checkpoint = next(checkpoints, None)
            if time.monotonic() - start > 650:
                raise TimeoutError(f"Editor {editor.pid} is still active. Inspect {folder / 'automation.log'}")
            time.sleep(.15)
    if feed:
        with feed.lock:
            results.append(dict(vars(feed.traffic)))
        (folder / "traffic.json").write_text(json.dumps(results, indent=2))
    report = folder / "Automation/index.json"
    if editor.returncode or not report.is_file():
        raise RuntimeError(f"Editor exit {editor.returncode}, inspect {folder / 'automation.log'}")
    data = json.loads(report.read_text("utf-8-sig"))
    if (len(data["tests"]) != 1 or data["tests"][0]["fullTestPath"] != scenario or data["failed"] or
            data["inProcess"] or data["notRun"] or data["succeeded"] + data["succeededWithWarnings"] != 1):
        raise RuntimeError(f"Check {report}")
    entries = data["tests"][0]["entries"]
    if not any("PREVIEW=" in line["event"]["message"] for line in entries):
        raise RuntimeError("The test did not complete the requested path")
    pictures = ["Courtyard", "Offer", "Board6", "Starfall", "Board8", "Restored"] if feed else ["Offline"]
    for name in pictures:
        if not (folder / (name + ".png")).is_file():
            raise RuntimeError("Missing " + name)
    if feed:
        if checkpoint or len(results) != 5 or results[1]["images"] < 2 or any(r["images"] for r in results[2:]):
            raise RuntimeError(f"Unexpected transfer counts {results}")
        print(f"Requests by release (first includes a damaged transfer) {[x['images'] for x in results]}")
    print("Verified", folder, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, default=Path("G:/Program Files/Epic Games/UE_5.9"))
    parser.add_argument("--out", type=Path, required=True)
    opts = parser.parse_args()
    root = opts.out.resolve()
    busy = subprocess.check_output(["powershell.exe", "-NoProfile", "-Command",
        '''Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" | Where-Object {$_.CommandLine -like '*ElyGambit.uproject*'} | Select-Object -ExpandProperty ProcessId'''],
        creationflags=subprocess.CREATE_NO_WINDOW)
    if busy.strip():
        raise RuntimeError("An editor is already using ElyGambit")
    root.mkdir(parents=True, exist_ok=False)
    feed = TestFeed(Catalog(*locations()[:2]), root / "test-published")
    with listen(feed) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            run_editor(opts.engine, root, feed)
        finally:
            server.shutdown()
            thread.join()
    run_editor(opts.engine, root, None)


if __name__ == "__main__":
    main()
