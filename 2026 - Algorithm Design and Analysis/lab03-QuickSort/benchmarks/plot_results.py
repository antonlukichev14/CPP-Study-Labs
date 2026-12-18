"""Build static plots and summaries from lab03_benchmark CSV measurements."""

import argparse
import csv
import json
import platform
import statistics
from collections import defaultdict
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


def processor_name():
    if platform.system() == "Windows":
        import winreg

        with winreg.OpenKey(
            winreg.HKEY_LOCAL_MACHINE,
            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0",
        ) as key:
            return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
    return platform.processor() or platform.machine()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?",
                        default=Path(__file__).parent / "results")
    parser.add_argument("--threshold", type=int, required=True,
                        help="Manually selected cutoff; does not modify C++ source")
    parser.add_argument("--date", required=True, help="Measurement date, YYYY-MM-DD")
    args = parser.parse_args()
    environment = dict(
        line.split("=", 1)
        for line in (args.directory / "environment.txt").read_text(encoding="utf-8").splitlines()
        if "=" in line
    )
    groups = defaultdict(list)
    with (args.directory / "raw.csv").open(newline="", encoding="utf-8") as source:
        for row in csv.DictReader(source):
            key = row["algorithm"], int(row["size"]), int(row["threshold"])
            groups[key].append(float(row["ns_per_array"]))

    stats = {}
    for key, times in groups.items():
        quartiles = statistics.quantiles(times, n=4, method="inclusive")
        stats[key] = statistics.median(times), quartiles[0], quartiles[2]
    with (args.directory / "summary.csv").open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out)
        writer.writerow(["algorithm", "size", "threshold", "median_ns_per_array",
                         "p25_ns_per_array", "p75_ns_per_array", "median_ns_per_element"])
        for (algorithm, size, threshold), (median, low, high) in sorted(stats.items()):
            writer.writerow([algorithm, size, threshold, median, low, high, median / size])

    sizes = sorted(size for algorithm, size, _ in stats if algorithm == "quick")
    crossing = None
    for left, right in zip(sizes, sizes[1:]):
        if (stats["insertion", left, 0][0] <= stats["quick", left, 1][0]
                and stats["insertion", right, 0][0] > stats["quick", right, 1][0]):
            crossing = [left, right]
            break
    large_sizes = sorted({size for algorithm, size, _ in stats if algorithm == "hybrid"})
    cutoffs = sorted({cutoff for algorithm, _, cutoff in stats if algorithm == "hybrid"})
    if args.threshold not in cutoffs:
        parser.error("The selected threshold has no hybrid measurements")
    scores = {
        cutoff: statistics.mean(stats["hybrid", n, cutoff][0] / n for n in large_sizes)
        for cutoff in cutoffs
    }
    cpu = processor_name()
    summary = {
        "measurement_date": args.date,
        "cpu": cpu,
        "os": platform.platform(),
        "build_environment": environment,
        "selected_threshold": args.threshold,
        "crossover_bracket": crossing,
        "mean_median_ns_per_element": scores,
        "best_measured_threshold": min(scores, key=scores.get),
        "matplotlib_version": matplotlib.__version__,
    }
    (args.directory / "summary.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    plt.rcParams.update({"font.size": 10, "axes.spines.top": False,
                         "axes.spines.right": False, "svg.fonttype": "none"})
    figure, (short, hybrid) = plt.subplots(1, 2, figsize=(13.5, 5.7))
    for algorithm, cutoff, label, color in [
        ("quick", 1, "QuickSort без вставок", "#2563eb"),
        ("insertion", 0, "Сортировка вставками", "#e76f21"),
    ]:
        values = [stats[algorithm, n, cutoff] for n in sizes]
        short.plot(sizes, [v[0] / 1000 for v in values], "o-", markersize=3,
                   label=label, color=color, linewidth=1.8)
        short.fill_between(sizes, [v[1] / 1000 for v in values],
                           [v[2] / 1000 for v in values], color=color, alpha=0.12)
    if crossing:
        short.axvspan(*crossing, color="#64748b", alpha=0.12,
                      label=f"Пересечение между {crossing[0]} и {crossing[1]}")
    short.axvline(args.threshold, color="#0f766e", linestyle="--",
                  label=f"Порог гибрида: {args.threshold}")
    short.set(title="Два алгоритма на коротких массивах",
              xlabel="Число элементов, n", ylabel="Время одного массива, мкс",
              xlim=(0, max(sizes)), ylim=(0, None))
    short.legend(loc="upper left", fontsize=8)

    for n, color in zip(large_sizes, ["#2563eb", "#9333ea"]):
        values = [stats["hybrid", n, cutoff] for cutoff in cutoffs]
        hybrid.plot(cutoffs, [v[0] / n for v in values], "o-", label=f"n = {n:,}",
                    color=color, linewidth=1.8, markersize=4)
        hybrid.fill_between(cutoffs, [v[1] / n for v in values],
                            [v[2] / n for v in values], color=color, alpha=0.12)
    hybrid.axvline(args.threshold, color="#0f766e", linestyle="--",
                   label=f"Выбрано: {args.threshold}")
    hybrid.set(title="Проверка порога в гибридной сортировке",
               xlabel="Порог перехода на сортировку вставками",
               ylabel="Время на элемент, нс")
    hybrid.set_xticks(cutoffs)
    hybrid.tick_params(axis="x", labelsize=8)
    hybrid.legend(fontsize=9)
    for axis in (short, hybrid):
        axis.grid(alpha=0.18)
        axis.set_axisbelow(True)
    figure.suptitle("Выбор порога QuickSort", fontsize=16, fontweight="bold")
    compiler = environment.get("compiler", "unknown compiler")
    compiler_label = "MSVC /O2" if compiler.startswith("MSVC") else compiler
    figure.text(0.5, 0.025,
                f"{args.date} · {cpu} · {compiler_label}, {environment.get('build', '')} · случайные int\n"
                "Медианы 7 повторов; полоса — 25–75%. Копирование и проверка вне замера.",
                ha="center", fontsize=9, color="#475569")
    figure.tight_layout(rect=(0, 0.09, 1, 0.93), w_pad=3)
    for extension in ("png", "svg"):
        figure.savefig(args.directory / f"threshold_comparison.{extension}", dpi=180)
    plt.close(figure)
    print(json.dumps(summary, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
