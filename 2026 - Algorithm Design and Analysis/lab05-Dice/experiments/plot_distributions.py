"""Plot the six Dice experiments against exact probabilities of independent dice."""

import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import MaxNLocator


def outcome_counts(count, sides):
    """Integer convolution: number of ordered outcomes for every possible sum."""
    ways = [1]
    for _ in range(count):
        following = [0] * (len(ways) + sides)
        for value, frequency in enumerate(ways):
            for face in range(1, sides + 1):
                following[value + face] += frequency
        ways = following
    return ways


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?",
                        default=Path(__file__).parent / "results")
    parser.add_argument("--date", required=True, help="Experiment date, YYYY-MM-DD")
    args = parser.parse_args()
    groups = defaultdict(dict)
    with (args.directory / "frequencies.csv").open(newline="", encoding="utf-8") as source:
        for row in csv.DictReader(source):
            key = int(row["count"]), int(row["sides"])
            value = int(row["value"])
            if value in groups[key]:
                raise ValueError(f"Duplicate sum {value} for {key}")
            groups[key][value] = int(row["frequency"]), int(row["trials"])
    expected_groups = {(count, sides) for sides in (6, 10) for count in (1, 2, 3)}
    if set(groups) != expected_groups:
        raise ValueError("The CSV must contain exactly 1d6, 2d6, 3d6, 1d10, 2d10, 3d10")
    environment = dict(
        line.split("=", 1)
        for line in (args.directory / "experiment.txt").read_text(encoding="utf-8").splitlines()
        if "=" in line
    )

    plt.rcParams.update({"font.size": 10, "axes.spines.top": False,
                         "axes.spines.right": False, "svg.fonttype": "none"})
    figure, axes = plt.subplots(2, 3, figsize=(13.5, 8), sharey="row")
    summaries = []
    probabilities = []
    shapes = {1: "равномерное", 2: "треугольное", 3: "колоколообразное"}
    for row_index, sides in enumerate((6, 10)):
        for col_index, count in enumerate((1, 2, 3)):
            label = f"{count}d{sides}"
            data = groups[count, sides]
            values = list(range(count, count * sides + 1))
            if set(data) != set(values):
                raise ValueError(f"Unexpected support for {label}")
            trials = data[values[0]][1]
            if trials <= 0 or any(n != trials or f < 0 for f, n in data.values()):
                raise ValueError(f"Invalid trial counts for {label}")
            if sum(f for f, _ in data.values()) != trials:
                raise ValueError(f"Frequencies do not sum to trials for {label}")

            ways = outcome_counts(count, sides)
            total_outcomes = sides ** count
            assert sum(ways) == total_outcomes
            empirical = [data[value][0] / trials for value in values]
            theoretical = [ways[value] / total_outcomes for value in values]
            mean = sum(value * p for value, p in zip(values, empirical))
            variance = sum((value - mean) ** 2 * p for value, p in zip(values, empirical))
            exact_mean = count * (sides + 1) / 2
            exact_variance = count * (sides * sides - 1) / 12
            summaries.append({
                "specification": label,
                "trials": trials,
                "shape": shapes[count],
                "sample_mean": mean,
                "theoretical_mean": exact_mean,
                "sample_variance": variance,
                "theoretical_variance": exact_variance,
                "max_absolute_probability_error": max(
                    abs(p - q) for p, q in zip(empirical, theoretical)),
            })
            for value, p, q in zip(values, empirical, theoretical):
                probabilities.append({"specification": label, "value": value,
                                      "frequency": data[value][0], "trials": trials,
                                      "empirical_probability": p, "exact_probability": q,
                                      "favorable_outcomes": ways[value],
                                      "total_outcomes": total_outcomes})

            axis = axes[row_index, col_index]
            axis.bar(values, [p * 100 for p in empirical], width=0.8,
                     color="#4387d3", alpha=0.8, label="Частоты бросков")
            axis.plot(values, [p * 100 for p in theoretical], "o-", markersize=3.5,
                      linewidth=1.5, color="#c75319", label="Точная вероятность")
            axis.set(title=f"{label} · {shapes[count]}", xlabel="Сумма очков",
                     xlim=(values[0] - 0.8, values[-1] + 0.8), ylim=(0, None))
            axis.xaxis.set_major_locator(MaxNLocator(nbins=9, integer=True))
            axis.text(0.98, 0.96, f"Среднее: {mean:.3f}\nТеория: {exact_mean:g}",
                      transform=axis.transAxes, ha="right", va="top", fontsize=9,
                      bbox={"facecolor": "white", "alpha": 0.9, "edgecolor": "none"})
            axis.grid(axis="y", alpha=0.18)
            axis.set_axisbelow(True)
        peak = max(1 / sides, max(
            frequency / trials
            for count in (1, 2, 3)
            for frequency, trials in groups[count, sides].values()
        ))
        axes[row_index, 0].set_ylim(0, peak * 100 * 1.3)
        axes[row_index, 0].set_ylabel("Вероятность, %")

    figure.suptitle("Распределения сумм игральных костей", fontsize=17, fontweight="bold")
    handles, labels = axes[0, 0].get_legend_handles_labels()
    figure.legend(handles, labels, loc="upper center", bbox_to_anchor=(0.5, 0.94),
                  ncol=2, frameon=False)
    figure.text(0.5, 0.025,
                f"{args.date} · по {int(environment['trials_per_specification']):,} бросков · "
                f"mt19937, seed {environment['seed']}\n"
                "Теория: число подходящих упорядоченных исходов / число всех исходов.",
                ha="center", fontsize=9, color="#475569")
    figure.tight_layout(rect=(0, 0.08, 1, 0.9), h_pad=2.2, w_pad=1.8)
    for extension in ("png", "svg"):
        figure.savefig(args.directory / f"distributions.{extension}", dpi=180)
    plt.close(figure)

    for filename, rows in (("summary.csv", summaries), ("probabilities.csv", probabilities)):
        with (args.directory / filename).open("w", newline="", encoding="utf-8") as out:
            writer = csv.DictWriter(out, fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)
    summary = {"experiment_date": args.date, "environment": environment,
               "distributions": summaries}
    (args.directory / "summary.json").write_text(
        json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    for record in summaries:
        print(f"{record['specification']}: mean {record['sample_mean']:.5f} "
              f"(theory {record['theoretical_mean']:g}), "
              f"max |p - P| {record['max_absolute_probability_error']:.6f}")


if __name__ == "__main__":
    main()
