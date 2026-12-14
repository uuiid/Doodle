"""step4b: 与 step4 相同

正负分离后不再区分 GUI 版与直线版求解, 此文件保留为兼容入口, 直接转调 step4。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import step4_solve

if __name__ == "__main__":
    step4_solve.main()
