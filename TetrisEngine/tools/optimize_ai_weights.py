#! /usr/bin/env python3

import argparse
import concurrent.futures
import json
import math
import os
import random
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path


WEIGHT_NAMES = (
    "landingHeight",
    "erodedPieces",
    "rowTransitions",
    "columnTransitions",
    "holes",
    "cumulativeWells",
    "holeDepth",
    "fourLineClear",
    "nonTetrisClear",
    "tetrisWellDepth",
    "tetrisReadyCells",
    "wellObstructions",
    "topOutRisk",
)

DEFAULT_WEIGHTS = (
    -4.500158825,
    3.41812681,
    -3.217888286,
    -9.348695305,
    -7.899265427,
    -3.385597224,
    0.0,
    0.0,
    0.0,
    0.0,
    0.0,
    0.0,
    0.0,
)

# Landing height and board defects remain penalties. Eroded pieces are rewarded,
# while cumulative wells may be either penalized for safety or rewarded to build
# a dedicated Tetris well.
WEIGHT_BOUNDS = (
    (-16.0, -0.01),
    (0.0, 24.0),
    (-16.0, 0.0),
    (-20.0, 0.0),
    (-20.0, 0.0),
    (-12.0, 12.0),
    (-16.0, 0.0),
    (0.0, 40.0),
    (-20.0, 0.0),
    (0.0, 20.0),
    (0.0, 8.0),
    (-20.0, 0.0),
    (-20.0, 0.0),
)


@dataclass(frozen=True)
class GameResult:
    turns: int
    cleared_rows: int
    tetrises: int


@dataclass(frozen=True)
class CandidateResult:
    weights: tuple[float, ...]
    games: tuple[GameResult, ...]
    target_rows: int

    @property
    def reached_target_all(self):
        return all(game.cleared_rows >= self.target_rows for game in self.games)

    @property
    def tetrises(self):
        return sum(game.tetrises for game in self.games)

    @property
    def score(self):
        if self.reached_target_all:
            return (
                1,
                min(game.tetrises for game in self.games),
                self.tetrises,
                -sum(game.turns for game in self.games),
            )
        return (
            0,
            min(game.cleared_rows for game in self.games),
            sum(game.cleared_rows for game in self.games),
            self.tetrises,
        )


def parse_args():
    default_executable = (
        Path(__file__).resolve().parents[2]
        / "build"
        / "TetrisEngine"
        / "Release"
        / "TetrisEngine.exe"
    )
    parser = argparse.ArgumentParser(
        description=(
            "Search TetrisEngine AI weights, requiring a cleared-row target before "
            "maximizing four-row clears."
        )
    )
    parser.add_argument(
        "--executable",
        type=Path,
        default=default_executable,
        help=f"Release TetrisEngine executable (default: {default_executable})",
    )
    parser.add_argument(
        "--rows",
        type=positive_int,
        default=290,
        help="Required cleared rows per game (default: 290, level 29)",
    )
    parser.add_argument(
        "--max-turns",
        type=positive_int,
        default=5_000,
        help="Safety limit for pieces per game (default: 5000)",
    )
    parser.add_argument(
        "--sequences",
        type=positive_int,
        default=4,
        help="Training piece sequences (default: 4)",
    )
    parser.add_argument(
        "--validation-sequences",
        type=nonnegative_int,
        default=4,
        help="Unseen sequences used for final validation (default: 4)",
    )
    parser.add_argument(
        "--population",
        type=population_size,
        default=24,
        help="Differential-evolution population, at least 4 (default: 24)",
    )
    parser.add_argument(
        "--generations",
        type=positive_int,
        default=20,
        help="Optimization generations (default: 20)",
    )
    parser.add_argument(
        "--jobs",
        type=positive_int,
        default=max(1, os.cpu_count() or 1),
        help="Concurrent candidates (default: CPU count)",
    )
    parser.add_argument(
        "--depth",
        type=int,
        choices=(0, 1, 2),
        default=1,
        help="TetrisEngine AI search depth (default: 1)",
    )
    parser.add_argument("--seed", type=int, default=1, help="Random seed (default: 1)")
    parser.add_argument(
        "--timeout",
        type=positive_float,
        default=300.0,
        help="Seconds allowed for one game (default: 300)",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("ai-weight-search.json"),
        help="JSON result path (default: ai-weight-search.json)",
    )
    return parser.parse_args()


def positive_int(value):
    parsed = int(value)
    if parsed <= 0:
        raise argparse.ArgumentTypeError("must be greater than zero")
    return parsed


def nonnegative_int(value):
    parsed = int(value)
    if parsed < 0:
        raise argparse.ArgumentTypeError("must be non-negative")
    return parsed


def population_size(value):
    parsed = int(value)
    if parsed < 4:
        raise argparse.ArgumentTypeError("must be at least 4")
    return parsed


def positive_float(value):
    parsed = float(value)
    if not math.isfinite(parsed) or parsed <= 0:
        raise argparse.ArgumentTypeError("must be a finite number greater than zero")
    return parsed


def make_piece_sequence(rng, count):
    pieces = []
    while len(pieces) < count:
        bag = list(range(7))
        rng.shuffle(bag)
        pieces.extend(bag)
    return pieces[:count]


def write_piece_sequences(directory, prefix, count, turns, rng):
    paths = []
    for index in range(count):
        path = directory / f"{prefix}-{index + 1}.txt"
        pieces = make_piece_sequence(rng, turns + 2)
        path.write_text(" ".join(map(str, pieces)), encoding="ascii", newline="\n")
        paths.append(path)
    return paths


def weight_arguments(weights):
    return [f"{name}={value:.9g}" for name, value in zip(WEIGHT_NAMES, weights)]


def run_game(executable, sequence, weights, rows, max_turns, depth, timeout):
    command = [
        str(executable),
        "--file-data",
        str(sequence),
        "--max-nbr-blocks",
        str(max_turns),
        "--max-cleared-rows",
        str(rows),
        "--depth",
        str(depth),
        "--ai",
        *weight_arguments(weights),
        "--output",
        "turns",
        "--output",
        "cleared-rows",
        "--output",
        "cleared-rows-4",
    ]
    completed = subprocess.run(
        command,
        capture_output=True,
        text=True,
        timeout=timeout,
        check=False,
    )
    if completed.returncode != 0:
        detail = completed.stderr.strip() or completed.stdout.strip()
        raise RuntimeError(
            f"TetrisEngine exited with {completed.returncode}: {detail}"
        )

    fields = completed.stdout.split()
    if len(fields) != 3:
        raise RuntimeError(f"Unexpected TetrisEngine output: {completed.stdout!r}")
    try:
        return GameResult(
            turns=int(fields[0]),
            cleared_rows=int(fields[1]),
            tetrises=int(fields[2]),
        )
    except ValueError as error:
        raise RuntimeError(
            f"Unexpected TetrisEngine output: {completed.stdout!r}"
        ) from error


def evaluate_candidate(
    executable, sequences, weights, rows, max_turns, depth, timeout
):
    games = tuple(
        run_game(
            executable,
            sequence,
            weights,
            rows,
            max_turns,
            depth,
            timeout,
        )
        for sequence in sequences
    )
    return CandidateResult(tuple(weights), games, rows)


def evaluate_population(
    executable, sequences, population, rows, max_turns, depth, timeout, jobs
):
    results = [None] * len(population)
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as executor:
        futures = {
            executor.submit(
                evaluate_candidate,
                executable,
                sequences,
                weights,
                rows,
                max_turns,
                depth,
                timeout,
            ): index
            for index, weights in enumerate(population)
        }
        for future in concurrent.futures.as_completed(futures):
            results[futures[future]] = future.result()
    return results


def random_candidate(rng):
    return tuple(rng.uniform(low, high) for low, high in WEIGHT_BOUNDS)


def mutate_candidate(population, target_index, rng, differential_weight=0.8):
    choices = [index for index in range(len(population)) if index != target_index]
    first, second, third = rng.sample(choices, 3)
    return tuple(
        min(
            high,
            max(
                low,
                population[first][dimension]
                + differential_weight
                * (
                    population[second][dimension]
                    - population[third][dimension]
                ),
            ),
        )
        for dimension, (low, high) in enumerate(WEIGHT_BOUNDS)
    )


def crossover(target, mutant, rng, crossover_rate=0.9):
    forced_dimension = rng.randrange(len(target))
    return tuple(
        mutant[index]
        if index == forced_dimension or rng.random() < crossover_rate
        else target[index]
        for index in range(len(target))
    )


def print_result(label, result):
    game_summary = ", ".join(
        f"{game.cleared_rows} rows/{game.turns} turns/{game.tetrises} tetrises"
        for game in result.games
    )
    print(
        f"{label}: reached-target={result.reached_target_all}, "
        f"tetrises={result.tetrises}; {game_summary}"
    )
    print(f"  --ai {' '.join(weight_arguments(result.weights))}")


def result_to_json(result):
    return {
        "weights": dict(zip(WEIGHT_NAMES, result.weights)),
        "reachedTargetAll": result.reached_target_all,
        "totalTetrises": result.tetrises,
        "games": [
            {
                "turns": game.turns,
                "clearedRows": game.cleared_rows,
                "tetrises": game.tetrises,
            }
            for game in result.games
        ],
    }


def main():
    args = parse_args()
    executable = args.executable.resolve()
    if not executable.is_file():
        raise SystemExit(
            f"Release executable not found: {executable}\n"
            "Build it with: cmake --build build --config Release --parallel"
        )

    rng = random.Random(args.seed)
    with tempfile.TemporaryDirectory(prefix="mwetris-ai-") as temporary:
        sequence_directory = Path(temporary)
        training_sequences = write_piece_sequences(
            sequence_directory, "training", args.sequences, args.max_turns, rng
        )
        validation_sequences = write_piece_sequences(
            sequence_directory,
            "validation",
            args.validation_sequences,
            args.max_turns,
            rng,
        )

        population = [DEFAULT_WEIGHTS]
        population.extend(
            random_candidate(rng) for _ in range(args.population - 1)
        )
        results = evaluate_population(
            executable,
            training_sequences,
            population,
            args.rows,
            args.max_turns,
            args.depth,
            args.timeout,
            args.jobs,
        )
        print_result("Initial best", max(results, key=lambda result: result.score))

        for generation in range(1, args.generations + 1):
            trials = [
                crossover(
                    population[index],
                    mutate_candidate(population, index, rng),
                    rng,
                )
                for index in range(len(population))
            ]
            trial_results = evaluate_population(
                executable,
                training_sequences,
                trials,
                args.rows,
                args.max_turns,
                args.depth,
                args.timeout,
                args.jobs,
            )
            for index, trial_result in enumerate(trial_results):
                if trial_result.score > results[index].score:
                    population[index] = trials[index]
                    results[index] = trial_result

            best = max(results, key=lambda result: result.score)
            print_result(f"Generation {generation}", best)

        training_best = max(results, key=lambda result: result.score)
        if validation_sequences:
            validation_result = evaluate_candidate(
                executable,
                validation_sequences,
                training_best.weights,
                args.rows,
                args.max_turns,
                args.depth,
                args.timeout,
            )
            print_result("Validation", validation_result)
        else:
            validation_result = None

        output = {
            "settings": {
                "executable": str(executable),
                "rows": args.rows,
                "maxTurns": args.max_turns,
                "trainingSequences": args.sequences,
                "validationSequences": args.validation_sequences,
                "population": args.population,
                "generations": args.generations,
                "depth": args.depth,
                "seed": args.seed,
            },
            "trainingBest": result_to_json(training_best),
            "validation": (
                result_to_json(validation_result)
                if validation_result is not None
                else None
            ),
        }
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(output, indent=2) + "\n", encoding="utf-8", newline="\n"
        )
        print(f"Saved {args.output}")


if __name__=="__main__":
    main()
