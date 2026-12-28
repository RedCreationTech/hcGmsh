#!/usr/bin/env python3
"""Generate baseline-corrected synthetic mainshock-aftershock ground motion (PGA = 1.0 g)."""
import csv
import math
from pathlib import Path

OUT = Path(__file__).resolve().parent / "mainshock_aftershock_accel.csv"

def main():
    dt = 0.02
    n = 301  # 0.0 to 6.0 s
    ts = [i * dt for i in range(n)]
    acc = []
    for t in ts:
        # Mainshock packet centered at 1.4 s (2.8 Hz), aftershock centered at 4.2 s (3.2 Hz)
        env1 = math.exp(-((t - 1.40) / 0.42) ** 2)
        env2 = 0.68 * math.exp(-((t - 4.20) / 0.36) ** 2)
        sig1 = env1 * (math.sin(2.0 * math.pi * 2.8 * (t - 1.40)) + 0.30 * math.sin(2.0 * math.pi * 5.1 * (t - 1.40)))
        sig2 = env2 * (math.sin(2.0 * math.pi * 3.2 * (t - 4.20)) + 0.25 * math.sin(2.0 * math.pi * 6.0 * (t - 4.20)))
        acc.append(sig1 + sig2)

    # Zero-mean baseline correction and normalize peak to 1.0 g = 9.81 m/s^2
    mean_a = sum(acc) / len(acc)
    acc = [a - mean_a for a in acc]
    acc[0] = 0.0
    acc[-1] = 0.0
    peak = max(abs(a) for a in acc)
    acc = [a / peak * 9.81 for a in acc]

    with open(OUT, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        for t, a in zip(ts, acc):
            w.writerow([f"{t:.3f}", f"{a:.6f}"])

    print(f"WROTE {OUT}: {len(ts)} pts, peak={max(abs(a) for a in acc):.4f} m/s^2 (1.00 g)")

if __name__ == "__main__":
    main()
