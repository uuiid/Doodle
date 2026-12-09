"""step5: map_dna.json -> face_map_data.h / .cpp

通道顺序沿用已有头文件, 避免破坏接线约定。
输出: src/maya_plug/data/face_map_data.h/.cpp
"""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from config import ROOT, WORK

DATA_DIR = ROOT / "src" / "maya_plug" / "data"
HDR = DATA_DIR / "face_map_data.h"
CPP = DATA_DIR / "face_map_data.cpp"


def log(m):
    print("[step5] " + m, flush=True)


def read_existing_order():
    if not HDR.is_file():
        return None
    s = HDR.read_text(encoding="utf-8")
    m = re.search(r"k_channel_names\{(.*?)\};", s, re.S)
    if not m:
        return None
    return re.findall(r'"([^"]+)"', m.group(1))


def main():
    d = json.load(open(WORK / "map_dna_gui.json", encoding="utf-8"))
    n_in = d["input_count"]
    chans = d["channels"]

    order = read_existing_order()
    if not order:
        order = list(chans.keys())
        log("无既有头文件, 使用 map_dna.json 顺序")
    else:
        log("沿用既有通道顺序 %d 个" % len(order))

    missing = [n for n in order if n not in chans]
    if missing:
        log("错误: map_dna.json 缺少通道 %s" % missing)
        sys.exit(1)

    HDR.write_text("", encoding="utf-8")
    with open(HDR, "w", encoding="utf-8", newline="\n") as f:
        f.write("#pragma once\n\n")
        f.write("#include <array>\n#include <cstddef>\n#include <string_view>\n\n")
        f.write("namespace doodle::maya_plug::face_map {\n\n")
        f.write("constexpr std::size_t k_input_count{%d};\n" % n_in)
        f.write("constexpr std::size_t k_channel_count{%d};\n\n" % len(order))
        f.write("inline constexpr std::array<std::string_view, k_channel_count> k_channel_names{\n")
        for n in order:
            f.write('    "%s",\n' % n)
        f.write("};\n\n")
        f.write("inline constexpr std::array<double, k_channel_count> k_channel_ref_value{\n")
        for n in order:
            f.write("    %.17g,\n" % float(chans[n]["ref_value"]))
        f.write("};\n\n")
        f.write("inline constexpr std::array<double, k_channel_count * k_input_count> k_channel_coef{\n")
        for n in order:
            coef = chans[n]["coef"]
            for i in range(0, len(coef), 8):
                f.write("    " + ", ".join("%.17g" % c for c in coef[i : i + 8]) + ",\n")
        f.write("};\n\n")
        f.write("}  // namespace doodle::maya_plug::face_map\n")

    with open(CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write('#include "face_map_data.h"\n\n')
        f.write("namespace doodle::maya_plug::face_map {\n\n")
        f.write("static_assert(k_input_count * k_channel_count == k_channel_coef.size());\n")
        f.write("static_assert(k_channel_names.size() == k_channel_count);\n\n")
        f.write("}  // namespace doodle::maya_plug::face_map\n")

    errs = [chans[n]["rel_err"] for n in order]
    log("写入 %s" % HDR)
    log("通道 %d, 输入 %d, 系数 %d" % (len(order), n_in, len(order) * n_in))
    log("误差 平均 %.4f 最大 %.4f" % (sum(errs) / len(errs), max(errs)))
    log("文件 %.1f KB" % (HDR.stat().st_size / 1024))


if __name__ == "__main__":
    main()
