"""Run the fast, game-free Modmee regression checks from any directory."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[1]
CHECKS = ("core", "file_contracts", "runtime", "runner_lock", "pose_chain", "steady_hooks", "steady_dress", "steady_look", "steady_pose", "one_hold", "fast_checks", "save_beside", "settings_beside", "studio_beside", "eye_beside", "eye_says_why", "eye_again", "puton_steps", "rows_once", "row_cost", "smooth_motion", "panel_part", "smooth_keys", "long_ticks", "mesh_delivery", "face_refresh", "face_cost", "fault_pages", "tick_guard", "steady_tick", "steady_key", "steady_release", "face_hosts", "renderer_call", "iris_renderer", "known_setup", "browser_lifecycle", "iris_any", "barber_swaps",
          "gameplay_idle", "camera_release", "phone_cam", "tick_timing", "live_editor", "lead_scan", "wardrobe_slices", "rebuild", "wheel", "dress_echo", "sleep_turns", "salon_picks", "npc_scene", "npc_load", "near_person", "failed_pick", "jason_wardrobe", "bed_body", "world_copy", "persistence", "profile_safe", "settings_file", "garment", "preview_trace", "appearance_session", "import_switch", "jason_retry", "jason_timeline", "lucia_style", "tryon", "surprise",
          "palettes", "isolation", "editor_pose", "clothcolour", "face_copy", "copy_modes", "bodysteal", "bodyback", "body_tabs", "sliders", "panel_pointer", "steady_panel", "steady_threads",
          "garment_studio", "garment_reader", "garment_finished", "garment_name", "garment_pose", "garment_picture", "character_intake", "finished_model")


def run(name):
    start = time.monotonic()
    result = subprocess.run(
        [sys.executable, "-B", str(ROOT / "tests" / (name + ".py"))],
        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    return name, result.returncode, result.stdout, time.monotonic() - start


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-j", "--jobs", type=int, default=3, help="parallel test processes")
    parser.add_argument("--all", action="store_true", help="run every offline suite, including the importer tests")
    parser.add_argument("checks", nargs="*", help="suite names without .py (default: quick checks)")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("jobs must be positive")
    if args.all and args.checks:
        parser.error("choose either --all or individual suite names")
    available = sorted(p.stem for p in (ROOT / "tests").glob("*.py") if not p.name.startswith("_"))
    selected = available if args.all else list(dict.fromkeys(args.checks or CHECKS))
    for name in selected:
        if name not in available:
            parser.error("unknown check " + name)
    failures = []
    start = time.monotonic()
    with ThreadPoolExecutor(max_workers=min(len(selected), args.jobs)) as pool:
        for name, result, output, seconds in pool.map(run, selected):
            if result:
                failures.append(name)
            print(f"[{'FAIL' if result else 'PASS'}] {name} ({seconds:.2f}s)", flush=True)
            print(output.rstrip(), flush=True)
    print(f"Offline checks passed {len(selected)-len(failures)}/{len(selected)} in {time.monotonic()-start:.2f}s")
    if failures:
        print("Failed checks", ", ".join(failures), file=sys.stderr)
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
