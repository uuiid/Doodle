"""step4c: 与 step4 相同

早期无约束+尺度的方案已被 [0,1] 约束求解取代, 此文件保留为兼容入口, 直接转调 step4。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import step4_solve

if __name__ == "__main__":
    step4_solve.main()
