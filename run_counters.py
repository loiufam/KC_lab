#!/usr/bin/env python3
"""Run model counters on four in-memory exact-cover CNF encodings."""

from __future__ import annotations

import argparse
import csv
import importlib.util
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor, as_completed
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path


MC_ROOT = Path(__file__).resolve().parent
WORKSPACE = MC_ROOT.parent
ALGORITHM_ROOT = WORKSPACE / "Algorithm_DXD"
MATRIX_MODULE_PATH = ALGORITHM_ROOT / "data" / "ToCnf" / "matrix_to_cnf.py"
MANIFEST_PATH = ALGORITHM_ROOT / "data" / "benchmarks" / "benchmark_manifest.csv"
DEFAULT_RESULTS = MC_ROOT / "results"
ENCODINGS = ("pairwise", "ladder", "bitwise", "matrix")
SOLVER_ORDER = (
    "d4",
    "sharpSAT-td",
    "exactMC",
    "ganak",
    "dmc",
    "countAntom",
    "discount",
)

ANSI_ESCAPE_RE = re.compile(r"\x1B(?:[@-Z\\-_]|\[[0-?]*[ -/]*[@-~])")
TIME_PATTERNS = {
    "d4": re.compile(r"c\s+Final time:\s+([\d.eE+-]+)"),
    "sharpSAT-td": re.compile(r"c\s+o\s+Solved in\s+([\d.eE+-]+)\s+seconds"),
    "exactMC": re.compile(r"Total time cost:\s*([\d.eE+-]+)"),
    "ganak": re.compile(r"c\s+o\s+Total time \[Arjun\+GANAK\]:\s*([\d.eE+-]+)"),
    "dmc": re.compile(r"c\s+\[WORKER\s+\d+\]\s+Final time:\s*([\d.eE+-]+)"),
    "countAntom": re.compile(r"c\s+(?:wall clock|cpu)\s+time\.+:\s*([\d.eE+-]+)"),
}
SOLUTION_PATTERNS = {
    "d4": re.compile(r"^s\s+(-?\d+)\s*$", re.MULTILINE),
    "sharpSAT-td": re.compile(r"c\s+s\s+exact\s+arb\s+int\s+(-?\d+)"),
    "exactMC": re.compile(r"Number of models:\s*(-?\d+)"),
    "ganak": re.compile(r"c\s+s\s+exact\s+arb\s+int\s+(-?\d+)"),
    "dmc": re.compile(r"^s\s+(-?\d+)\s*$", re.MULTILINE),
    "countAntom": re.compile(r"c\s+model count\.+:\s*(-?\d+)"),
    "discount": re.compile(r"^s\s+(-?\d+)\s*$", re.MULTILINE),
}
FALLBACK_SOLUTION_PATTERNS = {
    "ganak": re.compile(r"c\s+o\s+intermediate count:\s*(-?\d+)"),
}
DECISION_PATTERNS = {
    "d4": re.compile(r"c\s+Number of decision:\s*(\d+)"),
}


@dataclass(frozen=True)
class SolverConfig:
    command: tuple[str, ...]
    success_returncodes: tuple[int, ...] = (0,)
    requires_flow_cutter: bool = False


SOLVERS = {
    "d4": SolverConfig((str(MC_ROOT / "d4"), "-mc", "{file}")),
    "sharpSAT-td": SolverConfig(
        (
            str(MC_ROOT / "sharpSAT"),
            "-decot",
            "0.01",
            "-decow",
            "100",
            "-tmpdir",
            "{tmpdir}",
            "-cs",
            "3500",
            "{file}",
        ),
        requires_flow_cutter=True,
    ),
    "exactMC": SolverConfig((str(MC_ROOT / "exactMC"), "ExactMC", "{file}")),
    "ganak": SolverConfig(
        (
            str(MC_ROOT / "ganak"),
            "--mode",
            "0",
            "--threads",
            "1",
            "--appmct",
            "60",
            "--arjun",
            "0",
            "--puura",
            "0",
            "--vivif",
            "0",
            "--td",
            "0",
            "{file}",
        )
    ),
    "dmc": SolverConfig(
        ("mpirun", "-np", "8", str(MC_ROOT / "DeMoniaC"), "-dmc", "{file}")
    ),
    "countAntom": SolverConfig(
        (str(MC_ROOT / "countAntom"), "--noThreads=1", "{file}"),
        success_returncodes=(0, 10),
    ),
    "discount": SolverConfig(
        (
            "mpirun",
            "-np",
            "4",
            str(MC_ROOT / "discount" / "build" / "discount"),
            "-m",
            "counter",
            "-i",
            "{file}",
        )
    ),
}


def load_matrix_module():
    spec = importlib.util.spec_from_file_location(
        "matrix_to_cnf", MATRIX_MODULE_PATH
    )
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot import {MATRIX_MODULE_PATH}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def read_manifest() -> list[dict[str, str]]:
    with MANIFEST_PATH.open(encoding="utf-8", newline="") as stream:
        rows = [
            row for row in csv.DictReader(stream) if row["dataset"] == "new"
        ]
    if not rows:
        raise ValueError("the benchmark manifest has no new ROME entries")
    return rows


def read_case_names(path: Path) -> set[str]:
    names = {
        token
        for line in path.read_text(encoding="utf-8").splitlines()
        for token in re.split(r"[,\s]+", line)
        if token
    }
    if not names:
        raise ValueError(f"case list is empty: {path}")
    return names


def select_cases(case_file: Path | None, limit: int) -> list[dict[str, str]]:
    rows = read_manifest()
    if case_file is not None:
        names = read_case_names(case_file)
        rows = [row for row in rows if row["instance"] in names]
        found = {row["instance"] for row in rows}
        missing = sorted(names - found)
        if missing:
            raise ValueError(f"cases not found in new ROME set: {', '.join(missing)}")
    rows.sort(key=lambda row: row["instance"])
    if limit > 0:
        rows = rows[:limit]
    return rows


def strip_ansi(text: str) -> str:
    return ANSI_ESCAPE_RE.sub("", text)


def parse_output(solver: str, output: str) -> tuple[str, str, str]:
    clean = strip_ansi(output)
    time_matches = TIME_PATTERNS.get(
        solver, re.compile(r"(?!x)x")
    ).findall(clean)
    count_matches = SOLUTION_PATTERNS[solver].findall(clean)
    if not count_matches and solver in FALLBACK_SOLUTION_PATTERNS:
        count_matches = FALLBACK_SOLUTION_PATTERNS[solver].findall(clean)
    decision_matches = DECISION_PATTERNS.get(solver, re.compile(r"(?!x)x")).findall(
        clean
    )
    return (
        time_matches[-1] if time_matches else "",
        count_matches[-1] if count_matches else "",
        decision_matches[-1] if decision_matches else "",
    )


def call_solver(
    solver: str,
    cnf_path: str,
    timeout: int,
    memory_gb: int,
    solver_jobs,
) -> dict[str, str]:
    config = SOLVERS[solver]
    with solver_jobs:
        temp_dir = tempfile.mkdtemp(prefix=f"mc_{solver}_", dir="/tmp")
        try:
            command = [
                part.format(file=cnf_path, tmpdir=temp_dir)
                for part in config.command
            ]
            if memory_gb > 0 and shutil.which("prlimit"):
                command = [
                    "prlimit",
                    f"--as={memory_gb * 1024 * 1024 * 1024}",
                    "--",
                    *command,
                ]
            env = os.environ.copy()
            env["PATH"] = str(MC_ROOT) + os.pathsep + env.get("PATH", "")
            started = time.perf_counter()
            process = subprocess.Popen(
                command,
                cwd=temp_dir,
                env=env,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                encoding="utf-8",
                errors="replace",
                start_new_session=True,
            )
            try:
                output, _ = process.communicate(timeout=timeout)
                exit_code: int | None = process.returncode
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                output, _ = process.communicate()
                exit_code = None
                output += f"\n[experiment] solver timeout after {timeout}s\n"
            wall_time = time.perf_counter() - started
            time_value, solutions, decisions = parse_output(solver, output)
            lower = strip_ansi(output).lower()
            if exit_code is None:
                status = "timeout"
            elif any(
                marker in lower
                for marker in ("bad_alloc", "out of memory", "memory limit")
            ):
                status = "memout"
            elif exit_code not in config.success_returncodes:
                status = "error"
            elif solutions:
                status = "success"
            else:
                status = "incomplete"
            return {
                "status": status,
                "time_s": time_value,
                "wall_time_s": f"{wall_time:.6f}",
                "solutions": solutions,
                "decisions": decisions,
                "exit_code": "" if exit_code is None else str(exit_code),
                "error": (
                    ""
                    if status == "success"
                    else " | ".join(
                        strip_ansi(output).strip().splitlines()[-3:]
                    )[:1000]
                ),
            }
        except Exception as error:
            return {
                "status": "error",
                "time_s": "",
                "wall_time_s": "",
                "solutions": "",
                "decisions": "",
                "exit_code": "",
                "error": str(error),
            }
        finally:
            shutil.rmtree(temp_dir, ignore_errors=True)


def process_case(
    case: dict[str, str],
    solvers: list[str],
    timeout: int,
    memory_gb: int,
    solver_jobs_count: int,
) -> list[dict[str, str]]:
    import threading

    matrix_module = load_matrix_module()
    input_path = ALGORITHM_ROOT / case["path"]
    sets, num_points, num_rows = matrix_module.read_exact_cover_matrix(
        str(input_path)
    )
    rows: list[dict[str, str]] = []
    fds: dict[str, int] = {}
    encoding_rows: dict[str, dict[str, str]] = {}
    try:
        for encoding in ENCODINGS:
            started = time.perf_counter()
            try:
                fd, total_vars, clause_count = (
                    matrix_module.encode_exact_cover_to_memfd(
                        sets, num_points, encoding
                    )
                )
                fds[encoding] = fd
                encoding_rows[encoding] = {
                    "status": "success",
                    "encoding_time_s": f"{time.perf_counter() - started:.6f}",
                    "cnf_vars": str(total_vars),
                    "cnf_clauses": str(clause_count),
                    "error": "",
                }
            except Exception as error:
                encoding_rows[encoding] = {
                    "status": "encoding_error",
                    "encoding_time_s": f"{time.perf_counter() - started:.6f}",
                    "cnf_vars": "",
                    "cnf_clauses": "",
                    "error": str(error),
                }

        semaphore = threading.Semaphore(solver_jobs_count)

        def run_solver_encodings(solver: str):
            local_rows = []
            with ThreadPoolExecutor(max_workers=len(ENCODINGS)) as executor:
                futures = {}
                for encoding in ENCODINGS:
                    meta = encoding_rows[encoding]
                    if meta["status"] != "success":
                        local_rows.append(
                            {
                                "encoding": encoding,
                                "solver": solver,
                                **meta,
                            }
                        )
                        continue
                    cnf_path = f"/proc/{os.getpid()}/fd/{fds[encoding]}"
                    future = executor.submit(
                        call_solver,
                        solver,
                        cnf_path,
                        timeout,
                        memory_gb,
                        semaphore,
                    )
                    futures[future] = encoding
                for future in as_completed(futures):
                    encoding = futures[future]
                    measured = future.result()
                    local_rows.append(
                        {
                            "encoding": encoding,
                            "solver": solver,
                            **encoding_rows[encoding],
                            **measured,
                        }
                    )
            return local_rows

        with ThreadPoolExecutor(max_workers=len(solvers)) as executor:
            futures = {
                executor.submit(run_solver_encodings, solver): solver
                for solver in solvers
            }
            for future in as_completed(futures):
                solver_rows = future.result()
                for row in solver_rows:
                    rows.append(
                        {
                            "dataset": case["dataset"],
                            "category": case["category"],
                            "instance": case["instance"],
                            "input": case["path"],
                            "rows": str(num_rows),
                            "cols": str(num_points),
                            **row,
                        }
                    )
    finally:
        for fd in fds.values():
            try:
                os.close(fd)
            except OSError:
                pass
    return rows


def process_batch(
    cases: list[dict[str, str]],
    solvers: list[str],
    timeout: int,
    memory_gb: int,
    solver_jobs: int,
) -> list[dict[str, str]]:
    rows: list[dict[str, str]] = []
    for case in cases:
        print(
            f"[worker {os.getpid()}] {case['instance']} "
            f"solvers={len(solvers)} encodings={len(ENCODINGS)}",
            flush=True,
        )
        rows.extend(
            process_case(
                case,
                solvers,
                timeout,
                memory_gb,
                solver_jobs,
            )
        )
    return rows


RAW_FIELDS = (
    "run_id",
    "dataset",
    "category",
    "instance",
    "input",
    "rows",
    "cols",
    "solver",
    "encoding",
    "status",
    "time_s",
    "wall_time_s",
    "solutions",
    "decisions",
    "encoding_time_s",
    "cnf_vars",
    "cnf_clauses",
    "exit_code",
    "error",
)
BEST_FIELDS = (
    "instance",
    "category",
    "solver",
    "status",
    "best_encoding",
    "best_time_s",
    "solutions",
    "successful_encodings",
    "timeouts",
    "errors",
    "error",
)


def write_raw(path: Path, rows: list[dict[str, str]]) -> None:
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(
            stream, fieldnames=RAW_FIELDS, extrasaction="ignore"
        )
        writer.writeheader()
        writer.writerows(sorted(rows, key=lambda row: (
            row["instance"], row["solver"], row["encoding"]
        )))


def aggregate(rows: list[dict[str, str]]) -> tuple[list[dict[str, str]], list[dict[str, str]]]:
    grouped: dict[tuple[str, str], list[dict[str, str]]] = {}
    for row in rows:
        grouped.setdefault((row["instance"], row["solver"]), []).append(row)
    best_rows = []
    for (instance, solver), group in sorted(grouped.items()):
        successes = [row for row in group if row["status"] == "success"]
        counts = {row["solutions"] for row in successes}
        if len(counts) > 1:
            status = "solution_mismatch"
            best = None
        elif successes:
            status = "success"
            best = min(
                successes,
                key=lambda row: (
                    float(row["time_s"] or row["wall_time_s"]),
                    ENCODINGS.index(row["encoding"]),
                ),
            )
        elif any(row["status"] == "timeout" for row in group):
            status = "timeout"
            best = None
        elif any(row["status"] == "memout" for row in group):
            status = "memout"
            best = None
        else:
            status = "error"
            best = None
        best_rows.append(
            {
                "instance": instance,
                "category": group[0]["category"],
                "solver": solver,
                "status": status,
                "best_encoding": best["encoding"] if best else "",
                "best_time_s": (
                    (best["time_s"] or best["wall_time_s"]) if best else ""
                ),
                "solutions": best["solutions"] if best else "",
                "successful_encodings": str(len(successes)),
                "timeouts": str(sum(row["status"] == "timeout" for row in group)),
                "errors": str(
                    sum(row["status"] not in ("success", "timeout") for row in group)
                ),
                "error": (
                    "successful encodings disagree on model count"
                    if len(counts) > 1
                    else ""
                ),
            }
        )

    summary = []
    for solver in sorted({row["solver"] for row in best_rows}):
        solver_rows = [row for row in best_rows if row["solver"] == solver]
        wins = {}
        for row in solver_rows:
            encoding = row["best_encoding"]
            if encoding:
                wins[encoding] = wins.get(encoding, 0) + 1
        summary.append(
            {
                "solver": solver,
                "instances": len(solver_rows),
                "success": sum(row["status"] == "success" for row in solver_rows),
                "timeout": sum(row["status"] == "timeout" for row in solver_rows),
                "errors": sum(
                    row["status"] not in ("success", "timeout")
                    for row in solver_rows
                ),
                "winning_encodings": json.dumps(wins, sort_keys=True),
            }
        )
    return best_rows, summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--solver",
        action="append",
        choices=("all", *SOLVER_ORDER),
        help="solver to run; may be repeated; default runs all seven counters",
    )
    parser.add_argument("--case-file", type=Path)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--timeout", type=int, default=1500)
    parser.add_argument("--workers", type=int, default=1)
    parser.add_argument("--batch-size", type=int, default=4)
    parser.add_argument("--solver-jobs", type=int, default=4)
    parser.add_argument("--memory-gb", type=int, default=12)
    parser.add_argument("--limit", type=int, default=0)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--resume", action="store_true")
    args = parser.parse_args()

    if args.timeout < 1:
        parser.error("--timeout must be >= 1")
    if args.workers < 1 or args.batch_size < 1 or args.solver_jobs < 1:
        parser.error("--workers, --batch-size, and --solver-jobs must be >= 1")
    if args.memory_gb < 0:
        parser.error("--memory-gb must be >= 0")

    requested = args.solver or ["all"]
    if "all" in requested:
        solvers = list(SOLVERS)
    else:
        solvers = list(dict.fromkeys(requested))
    missing = [solver for solver in solvers if solver not in SOLVERS]
    if missing:
        print(
            "[error] unavailable solver(s): "
            + ", ".join(missing)
            + ".",
            file=sys.stderr,
        )
        return 2
    for solver in solvers:
        config = SOLVERS[solver]
        executable = Path(config.command[0])
        if not shutil.which(str(executable)) and not executable.is_file():
            print(f"[error] missing solver executable: {executable}", file=sys.stderr)
            return 2
        if config.requires_flow_cutter and not (MC_ROOT / "flow_cutter_pace17").is_file():
            print(
                "[error] sharpSAT-TD requires MC_BINS/flow_cutter_pace17",
                file=sys.stderr,
            )
            return 2

    try:
        cases = select_cases(args.case_file, args.limit)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    run_id = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_dir = args.output_dir or DEFAULT_RESULTS / (
        f"rome3_counters_{run_id}"
    )
    output_dir = output_dir.resolve()
    raw_path = output_dir / "mc_runs.csv"
    if args.resume and not raw_path.is_file():
        parser.error(f"--resume requested but {raw_path} does not exist")

    print(
        f"instances={len(cases)} solvers={len(solvers)} encodings={len(ENCODINGS)} "
        f"workers={args.workers} solver_jobs={args.solver_jobs}"
    )
    if args.dry_run:
        for case in cases:
            print(f"{case['instance']}: {case['path']}")
        print("solvers: " + ", ".join(solvers))
        print("encodings: " + ", ".join(ENCODINGS))
        return 0

    output_dir.mkdir(parents=True, exist_ok=True)
    existing_rows = []
    if args.resume:
        with raw_path.open(encoding="utf-8", newline="") as stream:
            existing_rows = list(csv.DictReader(stream))
    completed = {
        (row["instance"], row["solver"], row["encoding"])
        for row in existing_rows
    }
    pending_cases = []
    for case in cases:
        missing_jobs = [
            solver
            for solver in solvers
            if any(
                (case["instance"], solver, encoding) not in completed
                for encoding in ENCODINGS
            )
        ]
        if missing_jobs:
            pending_cases.append((case, missing_jobs))

    all_rows = list(existing_rows)
    batch_size = args.batch_size
    context = __import__("multiprocessing").get_context("spawn")
    with ProcessPoolExecutor(
        max_workers=args.workers,
        mp_context=context,
    ) as executor:
        futures = {}
        for offset in range(0, len(pending_cases), batch_size):
            batch = pending_cases[offset : offset + batch_size]
            first_solvers = batch[0][1]
            if any(job_solvers != first_solvers for _, job_solvers in batch):
                # Resume can leave different missing solvers per case. Submit
                # one case in that uncommon path to keep result ownership clear.
                for case, job_solvers in batch:
                    future = executor.submit(
                        process_batch,
                        [case],
                        job_solvers,
                        args.timeout,
                        args.memory_gb,
                        args.solver_jobs,
                    )
                    futures[future] = [case]
            else:
                future = executor.submit(
                    process_batch,
                    [case for case, _ in batch],
                    first_solvers,
                    args.timeout,
                    args.memory_gb,
                    args.solver_jobs,
                )
                futures[future] = [case for case, _ in batch]

        for future in as_completed(futures):
            batch_cases = futures[future]
            try:
                batch_rows = future.result()
            except Exception as error:
                batch_rows = [
                    {
                        "dataset": case["dataset"],
                        "category": case["category"],
                        "instance": case["instance"],
                        "input": case["path"],
                        "rows": "",
                        "cols": "",
                        "solver": solver,
                        "encoding": encoding,
                        "status": "worker_error",
                        "time_s": "",
                        "wall_time_s": "",
                        "solutions": "",
                        "decisions": "",
                        "encoding_time_s": "",
                        "cnf_vars": "",
                        "cnf_clauses": "",
                        "exit_code": "",
                        "error": str(error),
                    }
                    for case, job_solvers in [(case, jobs) for case, jobs in pending_cases
                                              if case in batch_cases]
                    for solver in job_solvers
                    for encoding in ENCODINGS
                ]
                print(f"worker error: {error}", file=sys.stderr, flush=True)
            for row in batch_rows:
                row["run_id"] = run_id
            all_rows.extend(batch_rows)
            write_raw(raw_path, all_rows)
            print(
                f"completed batch {', '.join(case['instance'] for case in batch_cases)}",
                flush=True,
            )

    write_raw(raw_path, all_rows)
    best_rows, summary = aggregate(all_rows)
    with (output_dir / "mc_best.csv").open(
        "w", encoding="utf-8", newline=""
    ) as stream:
        writer = csv.DictWriter(stream, fieldnames=BEST_FIELDS)
        writer.writeheader()
        writer.writerows(best_rows)
    with (output_dir / "mc_summary.csv").open(
        "w", encoding="utf-8", newline=""
    ) as stream:
        writer = csv.DictWriter(
            stream,
            fieldnames=(
                "solver",
                "instances",
                "success",
                "timeout",
                "errors",
                "winning_encodings",
            ),
        )
        writer.writeheader()
        writer.writerows(summary)
    config = {
        "run_id": run_id,
        "cases": len(cases),
        "solvers": solvers,
        "requested_but_unavailable": [],
        "encodings": ENCODINGS,
        "timeout_s": args.timeout,
        "workers": args.workers,
        "solver_jobs": args.solver_jobs,
        "memory_gb": args.memory_gb,
        "cnf_storage": "Linux memfd",
        "best_rule": "minimum successful solver time; encoding order breaks ties",
    }
    (output_dir / "config.json").write_text(
        json.dumps(config, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )
    print(f"raw results: {raw_path}")
    print(f"best results: {output_dir / 'mc_best.csv'}")
    print(f"summary: {output_dir / 'mc_summary.csv'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
