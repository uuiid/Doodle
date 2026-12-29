"""step5: map_dna_b2.json -> face_map_data.h / .cpp

生成正负两套系数矩阵与可用性标记。通道顺序沿用既有头文件, 避免破坏接线约定。
输出: src/maya_plug/data/face_map_data.h/.cpp
"""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from config import CHANNEL_COUNT, INPUT_COUNT, MAP_JSON, PHONEMES, ROOT, SEM_OFFSET, WIDE_GUI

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


def write_flags(f, name, order, table):
    f.write("inline constexpr std::array<bool, k_channel_count> %s{\n" % name)
    for n in order:
        f.write("    %s,\n" % ("true" if n in table else "false"))
    f.write("};\n\n")


def write_array(f, name, order, table, n_in):
    f.write("inline constexpr std::array<double, k_channel_count * k_input_count> %s{\n" % name)
    for n in order:
        coef = table[n]["coef"] if n in table else [0.0] * n_in
        for i in range(0, len(coef), 8):
            f.write("    " + ", ".join("%.17g" % c for c in coef[i : i + 8]) + ",\n")
    f.write("};\n\n")


def main():
    d = json.load(open(MAP_JSON, encoding="utf-8"))
    n_in = d["input_count"]
    pos = d["channels_pos"]
    neg = d["channels_neg"]

    order = read_existing_order()
    if not order:
        order = d["channel_order"]
        log("无既有头文件, 使用 map_dna_b2.json 顺序")
    else:
        log("沿用既有通道顺序 %d 个" % len(order))

    phonemes = ["ctrlPhonemes_M." + name for name in PHONEMES]
    order = [name for name in order if name not in WIDE_GUI and name not in phonemes] + list(WIDE_GUI) + phonemes
    if n_in != INPUT_COUNT or len(order) != CHANNEL_COUNT or len(set(order)) != CHANNEL_COUNT:
        raise ValueError("控制器通道或 GUI 数量与映射定义不符")
    for name, index in WIDE_GUI.items():
        row = [0.0] * n_in
        row[index] = -0.1
        pos[name] = {"coef": row}
        neg.pop(name, None)

    missing = [n for n in order if n not in pos and n not in neg]
    if missing:
        log("警告: 两个方向都没有系数的通道 %s" % missing)

    with open(HDR, "w", encoding="utf-8", newline="\n") as f:
        f.write("#pragma once\n\n")
        f.write("#include <array>\n#include <cstddef>\n#include <string_view>\n\n")
        f.write("namespace doodle::maya_plug::face_map {\n\n")
        f.write("constexpr std::size_t k_input_count{%d};\n" % n_in)
        f.write("constexpr std::size_t k_g_ctrl_count{%d};\n" % SEM_OFFSET)
        f.write("constexpr std::size_t k_semantic_count{%d};\n" % len(phonemes))
        f.write("constexpr std::size_t k_channel_count{k_g_ctrl_count + k_semantic_count};\n\n")
        f.write("inline constexpr std::array<std::string_view, k_channel_count> k_channel_names{\n")
        for n in order:
            f.write('    "%s",\n' % n)
        f.write("};\n\n")

        write_flags(f, "k_channel_available_pos", order, pos)
        write_flags(f, "k_channel_available_neg", order, neg)
        write_array(f, "k_channel_coef_pos", order, pos, n_in)
        write_array(f, "k_channel_coef_neg", order, neg, n_in)

        f.write("}  // namespace doodle::maya_plug::face_map\n")

    with open(CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write('#include "face_map_data.h"\n\n')
        f.write("namespace doodle::maya_plug::face_map {\n\n")
        f.write("static_assert(k_input_count * k_channel_count == k_channel_coef_pos.size());\n")
        f.write("static_assert(k_input_count * k_channel_count == k_channel_coef_neg.size());\n")
        f.write("static_assert(k_channel_names.size() == k_channel_count);\n\n")
        f.write("}  // namespace doodle::maya_plug::face_map\n")

    ep = [pos[n]["rel_err"] for n in order if n in pos and n not in WIDE_GUI]
    en = [neg[n]["rel_err"] for n in order if n in neg]
    log("写入 %s" % HDR)
    log("通道 %d, 输入 %d" % (len(order), n_in))
    log("正向拟合 %d 通道, 固定映射 %d 通道, 误差 平均 %.4f 最大 %.4f" % (len(ep), len(WIDE_GUI), sum(ep) / len(ep), max(ep)))
    log("负向 %d 通道, 误差 平均 %.4f 最大 %.4f" % (len(en), sum(en) / len(en), max(en)))
    log("文件 %.1f KB" % (HDR.stat().st_size / 1024))


if __name__ == "__main__":
    main()
