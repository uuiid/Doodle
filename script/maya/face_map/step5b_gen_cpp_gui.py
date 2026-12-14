"""step5b: 与 step5 相同

GUI 版求解(step4)与直线求解现在共用同一个中间产物 map_dna_b2.json,
生成 C++ 的逻辑不再有区别, 此文件保留为兼容入口, 直接转调 step5。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import step5_gen_cpp

if __name__ == "__main__":
    step5_gen_cpp.main()
