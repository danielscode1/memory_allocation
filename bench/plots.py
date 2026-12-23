#!/usr/bin/env python3
"""
plots.py - summary tables and slide-ready figures from the benchmark CSV files.

    python3 plots.py [results_dir]          (default: results)

Reads   results/raw/throughput_runs.csv, memory.csv, aa_runs.csv, timeline/
Writes  results/summary_throughput.csv     one line per workload
        results/summary_memory.csv         one line per workload
        results/1_throughput.png           time to run each workload
        results/2_throughput_by_size.png   time vs block size
        results/3_memory_utilization.png   U for each workload
        results/4_memory_by_size.png       U vs block size
        results/5_memory_breakdown.png     where the heap goes at its peak
        results/6_memory_over_time_<workload>.png
        results/raw/aa_check.csv           segfit vs itself (quality check)

Needs pandas, numpy and matplotlib (pip3 install pandas matplotlib).
"""
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker as mticker
import numpy as np
import pandas as pd

RESULTS = sys.argv[1] if len(sys.argv) > 1 else "results"
RAW = os.path.join(RESULTS, "raw")

ALLOCATORS = ["simple", "segfit", "segfit_top"]   # in this order, where present in the data
COLOR = {"simple": "#257de0", "segfit": "#f47230", "segfit_top": "#2a9d8f"}
GRAY = "#555555"
MAIN = ["fixed_small", "random_mixed", "frag_fit", "frag_nofit"]
HEADER_BYTES = 8   # both allocators put an 8-byte header before each block

# What happens during each phase of the workloads, for the memory-over-time plots:
# (first op, last op, label). The frag workloads have 4 clear phases.
PHASES = {
    "frag_fit":   [(0, 20000, "allocate\n16 B / 512 B"), (20000, 30000, "free\n512 B"),
                   (30000, 40000, "allocate\n256 B"), (40000, 60000, "free all")],
    "frag_nofit": [(0, 20000, "allocate\n16 B / 512 B"), (20000, 30000, "free\n512 B"),
                   (30000, 40000, "allocate\n600 B"), (40000, 60000, "free all")],
}

plt.rcParams.update({
    "font.size": 13, "axes.titlesize": 15, "axes.titleweight": "bold",
    "axes.spines.top": False, "axes.spines.right": False,
    "axes.grid": False, "legend.frameon": False, "figure.dpi": 150,
})
RNG = np.random.default_rng(0)


# ---- helpers ------------------------------------------------------------

def present(df):
    """The allocators of ALLOCATORS that appear in this data, in ALLOCATORS order."""
    names = set(df.allocator)
    return [a for a in ALLOCATORS if a in names]


def offsets(n, width=0.8):
    """Bar offsets and bar width for n bars side by side within one group."""
    w = width / n
    return [(i - (n - 1) / 2) * w for i in range(n)], w

def save(fig, name):
    fig.tight_layout()
    fig.savefig(os.path.join(RESULTS, name), bbox_inches="tight")
    plt.close(fig)


def subtitle(ax, text):
    ax.text(0, 1.02, text, transform=ax.transAxes, fontsize=11, color=GRAY, va="bottom")


def human_time(seconds):
    if seconds < 1e-3:
        return f"{seconds * 1e6:.0f} µs"
    if seconds < 1:
        return f"{seconds * 1e3:.0f} ms" if seconds >= 0.01 else f"{seconds * 1e3:.1f} ms"
    return f"{seconds:.1f} s"


def human_bytes(n):
    for unit, size in (("MiB", 2**20), ("KiB", 2**10)):
        if n >= size:
            return f"{n / size:.0f} {unit}" if n / size >= 10 else f"{n / size:.1f} {unit}"
    return f"{n:.0f} B"


def size_of(workload):
    return int(workload.split("_")[1])


def median_ratio_ci(a, b, n=5000):
    """Ratio of medians median(a)/median(b) and its 95 % bootstrap confidence interval."""
    a, b = np.asarray(a), np.asarray(b)
    boot = [np.median(RNG.choice(a, len(a))) / np.median(RNG.choice(b, len(b))) for _ in range(n)]
    return np.median(a) / np.median(b), np.percentile(boot, 2.5), np.percentile(boot, 97.5)


# ---- metric 1: throughput -----------------------------------------------

def throughput(runs):
    allocs = present(runs)
    rows = []
    for w, d in runs.groupby("workload", sort=False):
        s, g = d[d.allocator == "simple"], d[d.allocator == "segfit"]
        ratio, lo, hi = median_ratio_ci(s.seconds, g.seconds)
        row = {"workload": w, "group": d.group.iloc[0], "ops": int(d.ops.iloc[0])}
        for a in allocs:
            da = d[d.allocator == a]
            row[f"{a}_seconds"] = da.seconds.median()
            row[f"{a}_ns_per_op"] = da.ns_per_op.median()
        row.update({"simple_vs_segfit": ratio, "ci95_low": lo, "ci95_high": hi, "runs": len(s)})
        if "segfit_top" in allocs:
            t = d[d.allocator == "segfit_top"]
            r2, lo2, hi2 = median_ratio_ci(t.seconds, g.seconds)
            row.update({"segfit_top_vs_segfit": r2, "segfit_top_ci95_low": lo2, "segfit_top_ci95_high": hi2})
        rows.append(row)
    summary = pd.DataFrame(rows)
    summary.round(6).to_csv(os.path.join(RESULTS, "summary_throughput.csv"), index=False)

    print("THROUGHPUT  (median time to run the workload)")
    for _, r in summary.iterrows():
        line = (f"  {r.workload:13s} simple {human_time(r.simple_seconds):>8s}   segfit {human_time(r.segfit_seconds):>8s}"
                f"   simple is x{r.simple_vs_segfit:.0f} slower [95% CI {r.ci95_low:.0f}-{r.ci95_high:.0f}]")
        if "segfit_top" in allocs:
            line += (f"   segfit_top {human_time(r.segfit_top_seconds):>8s}"
                     f" (x{r.segfit_top_vs_segfit:.2f} of segfit [{r.segfit_top_ci95_low:.2f}-{r.segfit_top_ci95_high:.2f}])")
        print(line)

    # Figure 1: one row per workload, one bar per allocator, labelled with its time.
    main = summary.set_index("workload").reindex([w for w in MAIN if w in set(summary.workload)])
    fig, ax = plt.subplots(figsize=(11, 5.2 + 0.8 * (len(allocs) - 2)))
    y = np.arange(len(main))[::-1]
    offs, h = offsets(len(allocs))
    for i, a in enumerate(allocs):
        secs = main[f"{a}_seconds"].values
        pos = y - offs[i]                      # first allocator on top
        ax.barh(pos, secs, height=h * 0.9, color=COLOR[a], label=a)
        for p, s in zip(pos, secs):
            ax.text(s * 1.12, p, human_time(s), va="center", fontsize=11)
    for yy, (_, r) in zip(y, main.iterrows()):
        ax.text(1.0, yy, f"×{r.simple_vs_segfit:.0f}", transform=ax.get_yaxis_transform(),
                ha="left", va="center", fontsize=14, fontweight="bold", color=COLOR["simple"])
    ax.set_xscale("log")
    ax.set_xlim(right=main[[f"{a}_seconds" for a in allocs]].values.max() * 8)
    ax.xaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: human_time(v)))
    ax.set_yticks(y)
    ax.set_yticklabels(main.index)
    ax.set_xlabel("time to run the workload (median, log scale)")
    ax.set_title("Throughput: time to run each workload", loc="left", pad=28)
    subtitle(ax, "shorter is better  ·  ×N = how many times slower simple is than segfit")
    if len(allocs) <= 2:
        ax.legend(loc="lower right", bbox_to_anchor=(1.0, 1.06), ncol=len(allocs))
    else:                                      # too wide for the title row: put it under the axis
        ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.16), ncol=len(allocs))
    save(fig, "1_throughput.png")

    # Figure 2: time vs block size.
    sweep = summary[summary.group == "size"].copy()
    if len(sweep):
        sweep["size"] = sweep.workload.map(size_of)
        sweep = sweep.sort_values("size")
        fig, ax = plt.subplots(figsize=(11, 5.2))
        for a in allocs:
            ax.plot(sweep["size"], sweep[f"{a}_seconds"], marker="o", lw=2.5, color=COLOR[a])
            ax.text(sweep["size"].iloc[-1] * 1.3, sweep[f"{a}_seconds"].iloc[-1], a,
                    color=COLOR[a], va="center", fontweight="bold")
        ax.set_xscale("log", base=2)
        ax.set_yscale("log")
        ax.set_xticks(sweep["size"])
        ax.set_xticklabels([human_bytes(s) for s in sweep["size"]])
        ax.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: human_time(v)))
        ax.set_xlabel("block size")
        ax.set_ylabel("time to run the workload")
        ax.set_title("Throughput vs block size", loc="left", pad=28)
        subtitle(ax, f"2,000 blocks allocated then freed, 50 rounds ({int(sweep.ops.iloc[0]):,} ops)  ·  lower is better")
        save(fig, "2_throughput_by_size.png")


# ---- quality check: A/A -------------------------------------------------

def aa_check(runs):
    labels = sorted(a for a in runs.allocator.unique() if "#" in a)
    if len(labels) < 2:
        return
    rows = []
    for w, d in runs.groupby("workload", sort=False):
        a, b = d[d.allocator == labels[0]].seconds, d[d.allocator == labels[1]].seconds
        ratio, lo, hi = median_ratio_ci(a, b)
        cv = 100 * max(a.std() / a.mean(), b.std() / b.mean())
        rows.append({"workload": w, "ratio": ratio, "ci95_low": lo, "ci95_high": hi,
                     "max_cv_percent": cv, "no_order_bias": lo <= 1 <= hi, "low_noise": cv < 5})
    out = pd.DataFrame(rows)
    out.round(3).to_csv(os.path.join(RAW, "aa_check.csv"), index=False)
    print("\nA/A CHECK  (segfit vs itself: ratio should be 1, noise below 5 %)")
    for _, r in out.iterrows():
        print(f"  {r.workload:13s} ratio {r.ratio:.3f} [{r.ci95_low:.2f}-{r.ci95_high:.2f}]  noise {r.max_cv_percent:.1f} %"
              f"  -> {'OK' if r.no_order_bias and r.low_noise else 'CHECK'}")


# ---- metric 2: memory ---------------------------------------------------

def memory(mem):
    allocs = present(mem)
    rows = []
    for w, d in mem.groupby("workload", sort=False):
        d = d.set_index("allocator")
        row = {"workload": w, "group": d.group.iloc[0], "peak_requested_bytes": int(d.peak_requested.iloc[0])}
        for a in allocs:
            if a in d.index:
                r = d.loc[a]
                row[f"{a}_min_heap_bytes"] = int(r.min_heap)
                row[f"{a}_utilization"] = round(r.utilization, 4)
                headers = HEADER_BYTES * r.live_blocks_at_peak
                row[f"{a}_headers_pct"] = round(100 * headers / r.min_heap, 2)
                row[f"{a}_internal_frag_pct"] = round(100 * (r.internal_frag_at_peak - headers) / r.min_heap, 2)
                row[f"{a}_external_frag_pct"] = round(100 * r.external_frag_at_peak / r.min_heap, 2)
                row[f"{a}_monotone"] = r.monotone
        rows.append(row)
    summary = pd.DataFrame(rows)
    summary.to_csv(os.path.join(RESULTS, "summary_memory.csv"), index=False)

    print("\nMEMORY  (U = peak requested / smallest heap that works)")
    for _, r in summary.iterrows():
        print(f"  {r.workload:13s} " + "   ".join(f"{a} U = {r[f'{a}_utilization']:.3f}" for a in allocs))
    if (mem.monotone != "yes").any():
        print("  WARNING: H_min search not monotone for",
              mem[mem.monotone != "yes"][["workload", "allocator"]].values.tolist())

    # Figure 3: U per workload.
    main = summary.set_index("workload").reindex([w for w in MAIN if w in set(summary.workload)])
    fig, ax = plt.subplots(figsize=(11, 5.2))
    x = np.arange(len(main))
    offs, w = offsets(len(allocs))
    for i, a in enumerate(allocs):
        u = 100 * main[f"{a}_utilization"].values
        pos = x + offs[i]
        ax.bar(pos, u, width=w * 0.95, color=COLOR[a], label=a)
        for p, v in zip(pos, u):
            ax.text(p, v + 1.5, f"{v:.0f} %", ha="center", fontsize=12 if len(allocs) <= 2 else 10)
    ax.set_xticks(x)
    ax.set_xticklabels(main.index)
    ax.set_ylim(0, 110)
    ax.yaxis.set_major_formatter(mticker.PercentFormatter())
    ax.set_ylabel("U = peak requested / H_min")
    ax.set_title("Memory utilization", loc="left", pad=28)
    subtitle(ax, "H_min = smallest heap in which the workload runs  ·  higher is better (100 % = no waste)")
    ax.legend(loc="lower right", bbox_to_anchor=(1.0, 1.06), ncol=len(allocs))
    save(fig, "3_memory_utilization.png")

    # Figure 4: U vs block size (both allocators: 8-byte header, no rounding).
    sweep = summary[summary.group == "size"].copy()
    if len(sweep):
        sweep["size"] = sweep.workload.map(size_of)
        sweep = sweep.sort_values("size")
        same = all(np.allclose(sweep.simple_utilization, sweep[f"{a}_utilization"], atol=0.005) for a in allocs)
        fig, ax = plt.subplots(figsize=(11, 5.2))
        if same:
            u = 100 * sweep.simple_utilization
            ax.plot(sweep["size"], u, marker="o", lw=2.5, color=GRAY, label=" = ".join(allocs))
        else:
            for a in allocs:
                u = 100 * sweep[f"{a}_utilization"]
                ax.plot(sweep["size"], u, marker="o", lw=2.5, color=COLOR[a], label=a)
        for s, v in zip(sweep["size"], 100 * sweep.simple_utilization):
            ax.text(s, v - 7, f"{v:.0f} %", ha="center", fontsize=11)
        ax.set_xscale("log", base=2)
        ax.set_xticks(sweep["size"])
        ax.set_xticklabels([human_bytes(s) for s in sweep["size"]])
        ax.set_ylim(0, 105)
        ax.yaxis.set_major_formatter(mticker.PercentFormatter())
        ax.set_xlabel("block size")
        ax.set_ylabel("U")
        ax.set_title("Memory utilization vs block size", loc="left", pad=28)
        subtitle(ax, "every allocator adds an 8-byte header to each block: it costs 33 % at 16 B, almost nothing above 1 KiB")
        ax.legend(loc="lower right")
        save(fig, "4_memory_by_size.png")

    # Figure 5: breakdown of H_min at the moment the heap is highest.
    # headers  = 8 bytes of metadata per live block (both allocators)
    # leftover = rest of R - P: bytes inside a block beyond request + header
    #            (internal fragmentation; segfit only, when a free block is not split)
    mem = mem.copy()
    mem["headers"] = HEADER_BYTES * mem.live_blocks_at_peak
    mem["other"] = mem.internal_frag_at_peak - mem.headers + mem.unused_tail
    parts = [("requested (P)", "requested_at_peak", "#4d4d4d"),
             ("headers (8 B per block)", "headers", "#b5b5b5"),
             ("holes (external fragmentation)", "external_frag_at_peak", "#e4572e"),
             ("other (leftovers in blocks, end marker)", "other", "#eeeeee")]
    order = [(w, a) for w in MAIN for a in allocs
             if len(mem[(mem.workload == w) & (mem.allocator == a)])]
    fig, ax = plt.subplots(figsize=(11, 5.8 + 0.6 * (len(allocs) - 2) * 4 / 2))
    y = np.arange(len(order))[::-1]
    for yy, (w, a) in zip(y, order):
        r = mem[(mem.workload == w) & (mem.allocator == a)].iloc[0]
        left = 0
        for label, col, color in parts:
            share = 100 * r[col] / r.min_heap
            ax.barh(yy, share, left=left, height=0.7, color=color,
                    label=label if (w, a) == order[0] else None)
            if share >= 6:
                ax.text(left + share / 2, yy, f"{share:.0f} %", ha="center", va="center", fontsize=11,
                        color="white" if color in ("#4d4d4d", "#e4572e") else "black")
            left += share
    ax.set_yticks(y)
    ax.set_yticklabels([f"{w}  ·  {a}" for w, a in order])
    for tick, (w, a) in zip(ax.get_yticklabels(), order):
        tick.set_color(COLOR[a])
    ax.set_xlim(0, 100)
    ax.xaxis.set_major_formatter(mticker.PercentFormatter())
    ax.set_xlabel("share of H_min, at the moment the heap is highest")
    ax.set_title("Where the memory goes", loc="left", pad=28)
    subtitle(ax, "H_min = requested + headers + holes  ·  internal fragmentation (leftovers) stays below 0.1 %")
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.12), ncol=2, fontsize=11)
    save(fig, "5_memory_breakdown.png")


def memory_over_time():
    """One figure per workload: the memory the program asks for (gray area),
    and how high each allocator's heap goes (colored lines)."""
    for w in MAIN:
        files = {a: os.path.join(RAW, "timeline", f"timeline_{w}_{a}.csv") for a in ALLOCATORS}
        files = {a: f for a, f in files.items() if os.path.exists(f)}
        if "simple" not in files or len(files) < 2:
            continue
        data = {a: pd.read_csv(f) for a, f in files.items()}
        # Keep the outline readable: maximum over 120 windows of the run.
        bins = 120
        fig, ax = plt.subplots(figsize=(11, 5.2))
        scale = 2**20 if data["simple"].heap_top.max() >= 2**20 else 2**10
        unit = "MiB" if scale == 2**20 else "KiB"
        req = data["simple"].groupby(pd.cut(data["simple"].op, bins), observed=True).agg(op=("op", "max"), v=("requested", "max"))
        ax.fill_between(req.op, req.v / scale, step="post", color="#cfcfcf", label="requested (P)")
        styles = {"simple": "-", "segfit": "--", "segfit_top": ":"}
        for a in data:
            t = data[a]
            top = t.groupby(pd.cut(t.op, bins), observed=True).agg(op=("op", "max"), v=("heap_top", "max"))
            ls = styles.get(a, "-.")
            ax.step(top.op, top.v / scale, where="post", color=COLOR[a], lw=2.5, ls=ls,
                    label=f"{a}: top of the heap (H_min {human_bytes(t.min_heap.iloc[0])})")
        for start, end, label in PHASES.get(w, []):
            if start:
                ax.axvline(start, color="#999999", lw=1, ls=":")
            ax.text((start + end) / 2, 1.0, label, transform=ax.get_xaxis_transform(),
                    ha="center", va="bottom", fontsize=10, color=GRAY)
        ax.set_ylim(bottom=0)
        ax.set_xlim(0, data["simple"].op.max())
        ax.xaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v / 1000:.0f}k"))
        ax.set_xlabel("operation number (malloc or free)")
        ax.set_ylabel(unit)
        pad = 44 if w in PHASES else 28
        ax.set_title(f"Memory over time: {w}", loc="left", pad=pad)
        if w not in PHASES:
            subtitle(ax, "gap between a line and the gray area = headers + holes")
        ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.16), ncol=3 if len(data) <= 2 else 2, fontsize=10.5)
        save(fig, f"6_memory_over_time_{w}.png")


if __name__ == "__main__":
    path = os.path.join(RAW, "throughput_runs.csv")
    if os.path.exists(path):
        throughput(pd.read_csv(path))
    path = os.path.join(RAW, "aa_runs.csv")
    if os.path.exists(path):
        aa_check(pd.read_csv(path))
    path = os.path.join(RAW, "memory.csv")
    if os.path.exists(path):
        memory(pd.read_csv(path))
    memory_over_time()
    print(f"\nfigures and summaries: {RESULTS}/   raw data: {RAW}/")
