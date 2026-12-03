#!/usr/bin/env python3
"""Build the Iron Vanguard Phalanx preview using its archived soundtrack."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from demo_video import run_demo

if __name__ == "__main__":
    run_demo(Path(__file__), "a92ed4c9-2d86-4679-a5c9-7db4556a3a1e.wav")
