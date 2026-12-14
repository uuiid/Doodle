"""run_all.py: 按顺序跑完整流水线

用法:
  python run_all.py                  # 全部重跑
  python run_all.py --solver qp      # 用 QP 求解
  python run_all.py --skip-maya      # 跳过采集, 只重算(需已有探针数据)
  python run_all.py --only solve     # 只跑指定步骤
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from config import MAYA_BIN, WORK

HERE = Path(__file__).resolve().parent


def log(m):
    print("=" * 60, flush=True)
    print("[run_all] " + m, flush=True)


def maya_env():
    build = Path(r"E:\build\master\Ninja_RelWithDebInfo")
    env = os.environ.copy()
    env["MAYA_APPDATA"] = str(WORK / "maya_prefs")
    env["MAYA_MODULE_PATH"] = str(build / "plug" / "maya")
    env["PATH"] = str(build / "bin") + os.pathsep + env.get("PATH", "")
    return env


def run_maya(script):
    log("mayapy %s" % script.name)
    r = subprocess.run([str(MAYA_BIN), str(script)], env=maya_env(), cwd=str(HERE))
    if r.returncode != 0:
        raise SystemExit("失败: %s (exit %d)" % (script.name, r.returncode))


def run_py(script, *extra):
    log("python %s %s" % (script.name, " ".join(extra)))
    r = subprocess.run([sys.executable, str(script), *extra], cwd=str(HERE))
    if r.returncode != 0:
        raise SystemExit("失败: %s (exit %d)" % (script.name, r.returncode))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--solver", choices=["coord", "qp"], default="coord")
    ap.add_argument("--skip-maya", action="store_true")
    ap.add_argument("--only", choices=["probe", "sample", "solve", "gen", "error", "verify"], default=None)
    args = ap.parse_args()

    WORK.mkdir(parents=True, exist_ok=True)
    (WORK / "maya_prefs").mkdir(parents=True, exist_ok=True)
    o = args.only

    if not args.skip_maya and o in (None, "probe"):
        run_maya(HERE / "step1_probe_f.py")
    if not args.skip_maya and o in (None, "sample"):
        run_maya(HERE / "step2_sample_g.py")
    if o in (None, "solve"):
        run_py(HERE / "step4_solve.py", "--solver", args.solver)
    if o in (None, "gen"):
        run_py(HERE / "step5_gen_cpp.py")
    if o in ("error",):
        run_py(HERE / "step6_error_map.py")
    if o in ("verify",):
        run_maya(HERE / "step7_verify.py")

    log("完成. 下一步: cmake_build debug_maya, 然后 python run_all.py --only verify")


if __name__ == "__main__":
    main()
