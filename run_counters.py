#!/usr/bin/env python3
"""Run seven model counters on four in-memory exact-cover CNF encodings."""

from __future__ import annotations

import argparse
import atexit
import contextlib
import csv
import importlib.util
import json
import os
import re
import resource
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, as_completed, wait
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path


MC_ROOT = Path(__file__).resolve().parent
WORKSPACE = MC_ROOT.parent
ALGORITHM_ROOT = WORKSPACE / "Algorithm_DXD"
MATRIX_MODULE_PATH = ALGORITHM_ROOT / "data" / "ToCnf" / "matrix_to_cnf.py"
MANIFEST_PATH = ALGORITHM_ROOT / "data" / "benchmarks" / "benchmark_manifest.csv"
DEFAULT_RESULTS = MC_ROOT / "results"
GIB = 1024**3
DEFAULT_MEMORY_GB = 40
DEFAULT_MPI_PROCS = 8
OUTPUT_TAIL_BYTES = 8 * 1024 * 1024

ENCODINGS = ("pairwise", "ladder", "bitwise", "matrix")
SOLVER_GROUPS = (
    ("d4", "sharpSAT-td"),
    ("exactMC", "ganak"),
    ("dmc", "countAntom", "discount"),
)
GROUP_CONCURRENCY = (2, 2, 1)
SOLVER_ORDER = tuple(solver for group in SOLVER_GROUPS for solver in group)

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
    # Open MPI --tag-output labels each line with [job,rank]<stream>.
    "dmc": re.compile(r"\[\d+,0\]<stdout>:[ \t]*s[ \t]+(-?\d+)[ \t\r]*$", re.MULTILINE),
    "countAntom": re.compile(r"c\s+model count\.+:\s*(-?\d+)"),
    "discount": re.compile(r"^s\s+(-?\d+)\s*$", re.MULTILINE),
}
FALLBACK_SOLUTION_PATTERNS = {
    "ganak": re.compile(r"c\s+o\s+intermediate count:\s*(-?\d+)"),
}
DECISION_PATTERNS = {
    "d4": re.compile(r"c\s+Number of decision:\s*(\d+)"),
}
OOM_MARKERS = (
    "bad_alloc",
    "out of memory",
    "outofmemoryexception",
    "memory limit",
    "cannot allocate memory",
)

RAW_FIELDS = (
    "run_id",
    "group",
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
    "started_at",
    "finished_at",
    "error",
)
BEST_FIELDS = (
    "instance",
    "category",
    "solver",
    "group",
    "status",
    "best_encoding",
    "best_time_s",
    "solutions",
    "encodings_run",
    "successful_encodings",
    "timeouts",
    "errors",
    "error",
)
SUMMARY_FIELDS = (
    "solver",
    "group",
    "instances",
    "success",
    "timeout",
    "errors",
    "winning_encodings",
)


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
        (
            "mpirun",
            "-np",
            "{mpi}",
            "--tag-output",
            str(MC_ROOT / "DeMoniaC"),
            "-dmc",
            "{file}",
        )
    ),
    "countAntom": SolverConfig(
        (str(MC_ROOT / "countAntom"), "--noThreads=1", "{file}"),
        success_returncodes=(0, 10),
    ),
    "discount": SolverConfig(
        (
            "mpirun",
            "-np",
            "{mpi}",
            str(MC_ROOT / "discount" / "build" / "discount"),
            "-m",
            "counter",
            "-i",
            "{file}",
        )
    ),
}


class ExperimentInterrupted(RuntimeError):
    """Raised when the user asks the current experiment to stop."""


STOP_REQUESTED = threading.Event()
ACTIVE_LOCK = threading.Lock()
ACTIVE_PROCESSES: dict[int, subprocess.Popen] = {}
PRINT_LOCK = threading.Lock()


def emit(message: str) -> None:
    with PRINT_LOCK:
        print(message, flush=True)


def now_iso() -> str:
    return datetime.now().astimezone().isoformat(timespec="seconds")


def strip_ansi(text: str) -> str:
    return ANSI_ESCAPE_RE.sub("", text)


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


def parse_output(solver: str, output: str) -> tuple[str, str, str]:
    clean = strip_ansi(output)
    time_matches = TIME_PATTERNS.get(
        solver, re.compile(r"(?!x)x")
    ).findall(clean)
    count_matches = SOLUTION_PATTERNS[solver].findall(clean)
    if solver == "dmc":
        # The master's expression value can differ from the final model count.
        # Accept plain s lines for archived untagged output only.
        if not re.search(r"\[\d+,\d+\]<std(?:out|err)>:", clean):
            count_matches = re.findall(r"^s[ \t]+(-?\d+)[ \t\r]*$", clean, re.MULTILINE)
        if len(set(count_matches)) != 1:
            count_matches = []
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


def effective_memory_bytes(memory_gb: int) -> int:
    requested = memory_gb * GIB
    _, hard = resource.getrlimit(resource.RLIMIT_AS)
    if hard == resource.RLIM_INFINITY:
        return requested
    return min(requested, hard)


def apply_parent_memory_limit(memory_gb: int) -> None:
    if memory_gb <= 0:
        return
    target = effective_memory_bytes(memory_gb)
    soft, hard = resource.getrlimit(resource.RLIMIT_AS)
    try:
        if soft == resource.RLIM_INFINITY or soft > target:
            resource.setrlimit(resource.RLIMIT_AS, (target, hard))
        effective = target
        print(f"[experiment] Python parent memory limit: {effective / GIB:.1f} GiB")
    except (OSError, ValueError) as error:
        print(
            f"[warning] cannot set Python parent memory limit: {error}",
            file=sys.stderr,
        )


def _child_pids(pid: int) -> list[int]:
    path = Path(f"/proc/{pid}/task/{pid}/children")
    try:
        return [int(token) for token in path.read_text().split()]
    except (OSError, ValueError):
        return []


def descendant_pids(root_pid: int) -> list[int]:
    descendants: list[int] = []
    pending = [root_pid]
    seen = {root_pid}
    while pending:
        parent = pending.pop()
        for child in _child_pids(parent):
            if child in seen:
                continue
            seen.add(child)
            descendants.append(child)
            pending.append(child)
    return descendants


def _pid_alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return True


def signal_process_tree(
    process: subprocess.Popen,
    signum: int,
    descendants: list[int] | None = None,
) -> None:
    children = descendants if descendants is not None else descendant_pids(
        process.pid
    )
    with contextlib.suppress(ProcessLookupError, PermissionError):
        os.killpg(process.pid, signum)
    for pid in reversed(children):
        with contextlib.suppress(ProcessLookupError, PermissionError):
            os.kill(pid, signum)
    if process.poll() is None:
        with contextlib.suppress(ProcessLookupError, PermissionError):
            os.kill(process.pid, signum)


def terminate_process_tree(process: subprocess.Popen, grace_s: float = 5.0) -> None:
    descendants = descendant_pids(process.pid)
    signal_process_tree(process, signal.SIGTERM, descendants)
    deadline = time.monotonic() + grace_s
    while time.monotonic() < deadline:
        if process.poll() is not None and not any(
            _pid_alive(pid) for pid in descendants
        ):
            return
        time.sleep(0.1)
    signal_process_tree(process, signal.SIGKILL, descendants)
    with contextlib.suppress(subprocess.TimeoutExpired):
        process.wait(timeout=2)


def register_process(process: subprocess.Popen) -> None:
    with ACTIVE_LOCK:
        ACTIVE_PROCESSES[process.pid] = process


def unregister_process(process: subprocess.Popen) -> None:
    with ACTIVE_LOCK:
        ACTIVE_PROCESSES.pop(process.pid, None)


def active_process_snapshot() -> list[subprocess.Popen]:
    with ACTIVE_LOCK:
        return list(ACTIVE_PROCESSES.values())


def interrupt_active_processes(grace_s: float = 5.0) -> None:
    for process in active_process_snapshot():
        terminate_process_tree(process, grace_s=grace_s)


def handle_stop_signal(signum: int, _frame) -> None:
    STOP_REQUESTED.set()
    for process in active_process_snapshot():
        with contextlib.suppress(ProcessLookupError, PermissionError):
            signal_process_tree(process, signal.SIGTERM)
    raise KeyboardInterrupt


def _read_output_tail(stream) -> str:
    stream.flush()
    size = stream.tell()
    stream.seek(max(0, size - OUTPUT_TAIL_BYTES))
    return stream.read().decode("utf-8", errors="replace")


def _solver_command(
    solver: str,
    cnf_path: str,
    temp_dir: str,
    memory_gb: int,
    mpi_procs: int,
) -> list[str]:
    config = SOLVERS[solver]
    command = [
        part.format(file=cnf_path, tmpdir=temp_dir, mpi=str(mpi_procs))
        for part in config.command
    ]
    if memory_gb > 0 and shutil.which("prlimit"):
        command = [
            "prlimit",
            f"--as={effective_memory_bytes(memory_gb)}",
            "--",
            *command,
        ]
    return command


def _call_solver_process(
    solver: str,
    cnf_path: str,
    timeout: int,
    memory_gb: int,
    mpi_procs: int,
) -> dict[str, str]:
    config = SOLVERS[solver]
    temp_dir = tempfile.mkdtemp(prefix=f"mc_{solver}_", dir="/tmp")
    command = _solver_command(
        solver, cnf_path, temp_dir, memory_gb, mpi_procs
    )
    env = os.environ.copy()
    env["PATH"] = str(MC_ROOT) + os.pathsep + env.get("PATH", "")
    if config.command[0] == "mpirun":
        # Keep Open MPI session files inside the per-job cleanup directory.
        env["OMPI_MCA_orte_tmpdir_base"] = temp_dir
    started_at = now_iso()
    started = time.perf_counter()
    process: subprocess.Popen | None = None
    output_stream = None
    timed_out = False
    try:
        output_stream = tempfile.TemporaryFile(mode="w+b")
        process = subprocess.Popen(
            command,
            cwd=temp_dir,
            env=env,
            stdin=subprocess.DEVNULL,
            stdout=output_stream,
            stderr=subprocess.STDOUT,
            start_new_session=True,
        )
        register_process(process)
        deadline = time.monotonic() + timeout
        while process.poll() is None:
            if STOP_REQUESTED.is_set():
                terminate_process_tree(process, grace_s=2.0)
                raise ExperimentInterrupted
            if time.monotonic() >= deadline:
                timed_out = True
                terminate_process_tree(process, grace_s=2.0)
                break
            time.sleep(0.2)
        exit_code = process.poll()
        output = _read_output_tail(output_stream)
        if STOP_REQUESTED.is_set():
            raise ExperimentInterrupted
        wall_time = time.perf_counter() - started
        time_value, solutions, decisions = parse_output(solver, output)
        lower = strip_ansi(output).lower()
        if timed_out:
            status = "timeout"
            output += f"\n[experiment] solver timeout after {timeout}s\n"
        elif any(marker in lower for marker in OOM_MARKERS):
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
            "started_at": started_at,
            "finished_at": now_iso(),
            "error": (
                ""
                if status == "success"
                else " | ".join(
                    strip_ansi(output).strip().splitlines()[-3:]
                )[:1000]
            ),
        }
    except ExperimentInterrupted:
        raise
    except MemoryError:
        return {
            "status": "memout",
            "time_s": "",
            "wall_time_s": f"{time.perf_counter() - started:.6f}",
            "solutions": "",
            "decisions": "",
            "exit_code": "",
            "started_at": started_at,
            "finished_at": now_iso(),
            "error": "Python MemoryError while launching the solver",
        }
    except Exception as error:
        return {
            "status": "error",
            "time_s": "",
            "wall_time_s": f"{time.perf_counter() - started:.6f}",
            "solutions": "",
            "decisions": "",
            "exit_code": "",
            "started_at": started_at,
            "finished_at": now_iso(),
            "error": str(error),
        }
    finally:
        if process is not None:
            unregister_process(process)
            if process.poll() is None:
                terminate_process_tree(process, grace_s=1.0)
        if output_stream is not None:
            output_stream.close()
        shutil.rmtree(temp_dir, ignore_errors=True)


def call_solver(
    solver: str,
    cnf_path: str,
    timeout: int,
    memory_gb: int,
    solver_jobs=None,
    mpi_procs: int = DEFAULT_MPI_PROCS,
) -> dict[str, str]:
    """Run one solver, retaining the old semaphore argument for preflight code."""
    context = solver_jobs if solver_jobs is not None else contextlib.nullcontext()
    with context:
        return _call_solver_process(
            solver,
            cnf_path,
            timeout,
            memory_gb,
            mpi_procs,
        )


def _read_csv_rows(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as stream:
        return [
            {field: row.get(field, "") for field in RAW_FIELDS}
            for row in csv.DictReader(stream)
        ]


def _write_rows_atomic(
    path: Path,
    fieldnames: tuple[str, ...],
    rows: list[dict[str, str]],
) -> None:
    temporary = path.with_name(path.name + ".tmp")
    with temporary.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(
            stream, fieldnames=fieldnames, extrasaction="ignore"
        )
        writer.writeheader()
        writer.writerows(rows)
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(temporary, path)


def _row_key(row: dict[str, str]) -> tuple[str, str, str]:
    return (row["instance"], row["solver"], row["encoding"])


class RunStore:
    """Append completed runs immediately and load them for --resume."""

    def __init__(
        self,
        output_dir: Path,
        run_id: str,
        resume: bool,
    ) -> None:
        self.output_dir = output_dir
        self.run_id = run_id
        self.rows: dict[tuple[str, str, str], dict[str, str]] = {}
        self.lock = threading.Lock()
        self.output_dir.mkdir(parents=True, exist_ok=True)
        if resume:
            self._load_existing()

    def _load_existing(self) -> None:
        paths: list[Path] = []
        combined = self.output_dir / "runs.csv"
        if combined.is_file():
            paths.append(combined)
        legacy = self.output_dir / "mc_runs.csv"
        if legacy.is_file():
            paths.append(legacy)
        paths.extend(sorted(self.output_dir.glob("runs_*.csv")))
        if not paths:
            raise ValueError(
                f"--resume requires runs_<solver>.csv, runs.csv, or "
                f"mc_runs.csv in "
                f"{self.output_dir}"
            )
        for path in paths:
            for row in _read_csv_rows(path):
                if not (
                    row["instance"]
                    and row["solver"]
                    and row["encoding"]
                ):
                    continue
                self.rows[_row_key(row)] = row
        by_solver: dict[str, list[dict[str, str]]] = {}
        for row in self.rows.values():
            by_solver.setdefault(row["solver"], []).append(row)
        for solver, solver_rows in by_solver.items():
            _write_rows_atomic(
                self.solver_path(solver),
                RAW_FIELDS,
                sorted(
                    solver_rows,
                    key=lambda row: (
                        row["instance"],
                        ENCODINGS.index(row["encoding"])
                        if row["encoding"] in ENCODINGS
                        else len(ENCODINGS),
                    ),
                ),
            )

    def solver_path(self, solver: str) -> Path:
        return self.output_dir / f"runs_{solver}.csv"

    def has(self, instance: str, solver: str, encoding: str) -> bool:
        with self.lock:
            return (instance, solver, encoding) in self.rows

    def append(self, row: dict[str, str]) -> None:
        key = _row_key(row)
        with self.lock:
            if key in self.rows:
                return
            normalized = {
                field: row.get(field, "") for field in RAW_FIELDS
            }
            normalized["run_id"] = self.run_id
            path = self.solver_path(row["solver"])
            needs_header = not path.is_file() or path.stat().st_size == 0
            with path.open("a", encoding="utf-8", newline="") as stream:
                writer = csv.DictWriter(
                    stream, fieldnames=RAW_FIELDS, extrasaction="ignore"
                )
                if needs_header:
                    writer.writeheader()
                writer.writerow(normalized)
                stream.flush()
                os.fsync(stream.fileno())
            self.rows[key] = normalized

    def write_combined(self) -> Path:
        path = self.output_dir / "runs.csv"
        with self.lock:
            rows = sorted(
                self.rows.values(),
                key=lambda row: (
                    row["instance"],
                    SOLVER_ORDER.index(row["solver"])
                    if row["solver"] in SOLVER_ORDER
                    else len(SOLVER_ORDER),
                    ENCODINGS.index(row["encoding"])
                    if row["encoding"] in ENCODINGS
                    else len(ENCODINGS),
                ),
            )
            _write_rows_atomic(path, RAW_FIELDS, rows)
        return path


def _case_base(
    case: dict[str, str],
    group: str,
    solver: str,
    encoding: str,
) -> dict[str, str]:
    return {
        "dataset": case["dataset"],
        "category": case["category"],
        "instance": case["instance"],
        "input": case["path"],
        "rows": case.get("_rows", ""),
        "cols": case.get("_cols", ""),
        "group": group,
        "solver": solver,
        "encoding": encoding,
    }


def _encoding_failure_row(
    case: dict[str, str],
    group: str,
    solver: str,
    encoding: str,
    meta: dict[str, str],
) -> dict[str, str]:
    return {
        **_case_base(case, group, solver, encoding),
        "status": meta["status"],
        "time_s": "",
        "wall_time_s": "",
        "solutions": "",
        "decisions": "",
        "encoding_time_s": meta.get("encoding_time_s", ""),
        "cnf_vars": meta.get("cnf_vars", ""),
        "cnf_clauses": meta.get("cnf_clauses", ""),
        "exit_code": "",
        "started_at": "",
        "finished_at": now_iso(),
        "error": meta.get("error", ""),
    }


def group_label(index: int, solvers: tuple[str, ...] | list[str]) -> str:
    return f"g{index}:{'+'.join(solvers)}"


def run_solver_encodings(
    case: dict[str, str],
    solver: str,
    label: str,
    encodings: list[str],
    fds: dict[str, int],
    encoding_meta: dict[str, dict[str, str]],
    store: RunStore,
    timeout: int,
    memory_gb: int,
    mpi_procs: int,
) -> None:
    for encoding in encodings:
        if STOP_REQUESTED.is_set():
            raise ExperimentInterrupted
        if store.has(case["instance"], solver, encoding):
            continue
        meta = encoding_meta[encoding]
        if meta["status"] != "success":
            store.append(
                _encoding_failure_row(case, label, solver, encoding, meta)
            )
            emit(
                f"[{case['instance']}] {solver}/{encoding}: "
                f"{meta['status']}"
            )
            continue
        emit(
            f"[{case['instance']}] {solver}/{encoding}: running "
            f"({label})"
        )
        measured = call_solver(
            solver,
            f"/proc/{os.getpid()}/fd/{fds[encoding]}",
            timeout,
            memory_gb,
            mpi_procs=mpi_procs,
        )
        row = {
            **_case_base(case, label, solver, encoding),
            **meta,
            **measured,
        }
        store.append(row)
        emit(
            f"[{case['instance']}] {solver}/{encoding}: "
            f"{row['status']} time={row['time_s'] or row['wall_time_s']}s"
        )


def run_group(
    case: dict[str, str],
    group_number: int,
    label: str,
    solvers: list[str],
    encodings: list[str],
    fds: dict[str, int],
    encoding_meta: dict[str, dict[str, str]],
    store: RunStore,
    timeout: int,
    memory_gb: int,
    mpi_procs: int,
    stop_grace_s: float,
) -> None:
    emit(f"[{case['instance']}] group {label}: start")
    executor: ThreadPoolExecutor | None = None
    try:
        executor = ThreadPoolExecutor(
            max_workers=len(solvers),
            thread_name_prefix=f"counter_{group_number}",
        )
        futures = {
            executor.submit(
                run_solver_encodings,
                case,
                solver,
                label,
                encodings,
                fds,
                encoding_meta,
                store,
                timeout,
                memory_gb,
                mpi_procs,
            ): solver
            for solver in solvers
        }
        for future in as_completed(futures):
            future.result()
    except BaseException:
        STOP_REQUESTED.set()
        interrupt_active_processes(stop_grace_s)
        if executor is not None:
            executor.shutdown(wait=True, cancel_futures=True)
        raise
    else:
        assert executor is not None
        executor.shutdown(wait=True)
    emit(f"[{case['instance']}] group {label}: complete")


def encode_case(
    matrix_module,
    sets,
    num_points: int,
    encodings: list[str],
) -> tuple[dict[str, int], dict[str, dict[str, str]]]:
    fds: dict[str, int] = {}
    metadata: dict[str, dict[str, str]] = {}
    for encoding in encodings:
        if STOP_REQUESTED.is_set():
            raise ExperimentInterrupted
        started = time.perf_counter()
        try:
            fd, total_vars, clause_count = (
                matrix_module.encode_exact_cover_to_memfd(
                    sets, num_points, encoding
                )
            )
            fds[encoding] = fd
            metadata[encoding] = {
                "status": "success",
                "encoding_time_s": f"{time.perf_counter() - started:.6f}",
                "cnf_vars": str(total_vars),
                "cnf_clauses": str(clause_count),
                "error": "",
            }
        except MemoryError:
            metadata[encoding] = {
                "status": "memout",
                "encoding_time_s": f"{time.perf_counter() - started:.6f}",
                "cnf_vars": "",
                "cnf_clauses": "",
                "error": "Python MemoryError while encoding the CNF",
            }
        except Exception as error:
            metadata[encoding] = {
                "status": "encoding_error",
                "encoding_time_s": f"{time.perf_counter() - started:.6f}",
                "cnf_vars": "",
                "cnf_clauses": "",
                "error": str(error),
            }
        meta = metadata[encoding]
        emit(
            f"[encoding] {encoding}: {meta['status']} "
            f"time={meta['encoding_time_s']}s"
        )
    return fds, metadata


def mpi_capacity(slots: int, ranks: int) -> int:
    # Leave room for single-process work on larger hosts.
    capacity = slots // ranks
    return capacity - 1 if capacity > 2 else capacity


def run_parallel(case, missing, fds, metadata, store, timeout, memory_gb,
                 mpi_procs, stop_grace_s, cpu_slots):
    """Each MPI job costs mpi_procs slots. Keep enough MPI work to overlap
    the single-process tail."""
    queues = {True: [], False: []}
    for encoding in ENCODINGS:
        for solver in SOLVER_ORDER:
            if (solver, encoding) in missing:
                queues[SOLVERS[solver].command[0] == "mpirun"].append((solver, encoding))
    mpi, single = queues[True], queues[False]
    max_mpi = mpi_capacity(cpu_slots, mpi_procs)
    running = {}
    pool = ThreadPoolExecutor(max_workers=min(cpu_slots, len(missing)))
    try:
        while running or mpi or single:
            if STOP_REQUESTED.is_set():
                raise ExperimentInterrupted
            active_mpi = sum(running.values())
            free = cpu_slots - len(running) - active_mpi * (mpi_procs - 1)
            # Count a partial last wave as a full one.
            width = max(1, cpu_slots - mpi_procs)
            waves = (len(single) + width - 1) // width
            prefer_mpi = (
                bool(mpi) and free >= mpi_procs and active_mpi < max_mpi
                and (not active_mpi or len(mpi) > waves
                     or free >= mpi_procs + len(single))
            )
            queue = mpi if prefer_mpi else single
            if free and queue:
                available = int(next(line.split()[1] for line in
                    Path("/proc/meminfo").read_text().splitlines()
                    if line.startswith("MemAvailable:"))) * 1024
                if available < 4 * GIB:
                    if not running:
                        raise RuntimeError("Less than 4 GiB available; resume after freeing memory")
                else:
                    if min(shutil.disk_usage(path).free for path in
                           ("/tmp", store.output_dir)) < GIB:
                        raise RuntimeError("Less than 1 GiB free; clean disk before resuming")
                    solver, encoding = queue.pop(0)
                    future = pool.submit(
                        run_solver_encodings, case, solver, "parallel", [encoding],
                        fds, metadata, store, timeout, memory_gb, mpi_procs)
                    running[future] = prefer_mpi
                    continue
            done, _ = wait(running, return_when=FIRST_COMPLETED)
            for future in done:
                del running[future]
                future.result()
    except BaseException:
        STOP_REQUESTED.set()
        interrupt_active_processes(stop_grace_s)
        raise
    finally:
        pool.shutdown(wait=True, cancel_futures=True)


def run_case(
    case: dict[str, str],
    case_number: int,
    case_count: int,
    selected_solvers: list[str],
    selected_encodings: list[str],
    store: RunStore,
    timeout: int,
    memory_gb: int,
    mpi_procs: int,
    stop_grace_s: float,
    cpu_slots: int = 0,
) -> None:
    missing = {
        (solver, encoding)
        for solver in selected_solvers
        for encoding in selected_encodings
        if not store.has(case["instance"], solver, encoding)
    }
    if not missing:
        emit(
            f"[{case_number}/{case_count}] {case['instance']}: "
            "all requested rows already complete, skipped"
        )
        return
    needed_encodings = [
        encoding
        for encoding in selected_encodings
        if any(pair[1] == encoding for pair in missing)
    ]
    emit(
        f"[{case_number}/{case_count}] {case['instance']}: "
        f"pending={len(missing)} encodings={','.join(needed_encodings)}"
    )
    matrix_module = load_matrix_module()
    try:
        sets, num_points, num_rows = matrix_module.read_exact_cover_matrix(
            str(ALGORITHM_ROOT / case["path"])
        )
    except Exception as error:
        meta = {
            "status": "encoding_error",
            "encoding_time_s": "",
            "cnf_vars": "",
            "cnf_clauses": "",
            "error": f"cannot read input matrix: {error}",
        }
        for index, group in enumerate(SOLVER_GROUPS, start=1):
            solvers = [solver for solver in group if solver in selected_solvers]
            if not solvers:
                continue
            label = group_label(index, solvers)
            for solver in solvers:
                for encoding in needed_encodings:
                    if (solver, encoding) in missing:
                        store.append(
                            _encoding_failure_row(
                                case, label, solver, encoding, meta
                            )
                        )
        return

    case["_rows"] = str(num_rows)
    case["_cols"] = str(num_points)
    fds: dict[str, int] = {}
    try:
        fds, encoding_meta = encode_case(
            matrix_module,
            sets,
            num_points,
            needed_encodings,
        )
        if cpu_slots:
            run_parallel(case, missing, fds, encoding_meta, store, timeout,
                         memory_gb, mpi_procs, stop_grace_s, cpu_slots)
            return
        for index, group in enumerate(SOLVER_GROUPS, start=1):
            if STOP_REQUESTED.is_set():
                raise ExperimentInterrupted
            group_solvers = [
                solver
                for solver in group
                if solver in selected_solvers
                and any((solver, encoding) in missing for encoding in needed_encodings)
            ]
            if not group_solvers:
                continue
            group_encodings = [
                encoding
                for encoding in needed_encodings
                if any(
                    (solver, encoding) in missing
                    for solver in group_solvers
                )
            ]
            label = group_label(index, group_solvers)
            concurrency = GROUP_CONCURRENCY[index - 1]
            for offset in range(0, len(group_solvers), concurrency):
                batch_solvers = group_solvers[offset : offset + concurrency]
                batch_encodings = [
                    encoding
                    for encoding in group_encodings
                    if any(
                        (solver, encoding) in missing
                        for solver in batch_solvers
                    )
                ]
                run_group(
                    case,
                    index,
                    label,
                    batch_solvers,
                    batch_encodings,
                    fds,
                    encoding_meta,
                    store,
                    timeout,
                    memory_gb,
                    mpi_procs,
                    stop_grace_s,
                )
    finally:
        for fd in fds.values():
            with contextlib.suppress(OSError):
                os.close(fd)
        del sets
        emit(f"[{case['instance']}] CNF memfds released")


def run_experiment(
    cases: list[dict[str, str]],
    selected_solvers: list[str],
    selected_encodings: list[str],
    store: RunStore,
    timeout: int,
    memory_gb: int,
    mpi_procs: int,
    stop_grace_s: float,
    cpu_slots: int = 0,
) -> None:
    try:
        for index, case in enumerate(cases, start=1):
            if STOP_REQUESTED.is_set():
                raise ExperimentInterrupted
            run_case(
                case,
                index,
                len(cases),
                selected_solvers,
                selected_encodings,
                store,
                timeout,
                memory_gb,
                mpi_procs,
                stop_grace_s,
                cpu_slots,
            )
    finally:
        path = store.write_combined()
        emit(f"[experiment] partial/combined raw results: {path}")


def aggregate(
    rows: list[dict[str, str]],
    selected_solvers: list[str],
    selected_encodings: list[str],
) -> tuple[list[dict[str, str]], list[dict[str, str]]]:
    selected_solver_set = set(selected_solvers)
    selected_encoding_set = set(selected_encodings)
    filtered = [
        row
        for row in rows
        if row["solver"] in selected_solver_set
        and row["encoding"] in selected_encoding_set
    ]
    grouped: dict[tuple[str, str], list[dict[str, str]]] = {}
    for row in filtered:
        grouped.setdefault((row["instance"], row["solver"]), []).append(row)
    best_rows: list[dict[str, str]] = []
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
                    float(row["time_s"] or row["wall_time_s"] or "inf"),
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
                "group": group[0]["group"],
                "status": status,
                "best_encoding": best["encoding"] if best else "",
                "best_time_s": (
                    (best["time_s"] or best["wall_time_s"])
                    if best
                    else ""
                ),
                "solutions": best["solutions"] if best else "",
                "encodings_run": str(len(group)),
                "successful_encodings": str(len(successes)),
                "timeouts": str(
                    sum(row["status"] == "timeout" for row in group)
                ),
                "errors": str(
                    sum(
                        row["status"] not in ("success", "timeout")
                        for row in group
                    )
                ),
                "error": (
                    "successful encodings disagree on model count"
                    if len(counts) > 1
                    else ""
                ),
            }
        )

    summary: list[dict[str, str]] = []
    for solver in selected_solvers:
        solver_rows = [row for row in best_rows if row["solver"] == solver]
        wins: dict[str, int] = {}
        for row in solver_rows:
            encoding = row["best_encoding"]
            if encoding:
                wins[encoding] = wins.get(encoding, 0) + 1
        group_name = next(
            (
                group_label(index, group)
                for index, group in enumerate(SOLVER_GROUPS, start=1)
                if solver in group
            ),
            "",
        )
        summary.append(
            {
                "solver": solver,
                "group": group_name,
                "instances": str(len(solver_rows)),
                "success": str(
                    sum(row["status"] == "success" for row in solver_rows)
                ),
                "timeout": str(
                    sum(row["status"] == "timeout" for row in solver_rows)
                ),
                "errors": str(
                    sum(
                        row["status"] not in ("success", "timeout")
                        for row in solver_rows
                    )
                ),
                "winning_encodings": json.dumps(wins, sort_keys=True),
            }
        )
    return best_rows, summary


def command_template(solver: str, mpi_procs: int) -> str:
    return " ".join(
        part.format(
            file="{file}",
            tmpdir="{tmpdir}",
            mpi=str(mpi_procs),
        )
        for part in SOLVERS[solver].command
    )


def selected_groups(selected_solvers: list[str]) -> list[tuple[int, list[str]]]:
    groups = []
    for index, group in enumerate(SOLVER_GROUPS, start=1):
        members = [solver for solver in group if solver in selected_solvers]
        if members:
            groups.append((index, members))
    return groups


def validate_solvers(selected_solvers: list[str]) -> str | None:
    for solver in selected_solvers:
        config = SOLVERS[solver]
        if config.command[0] == "mpirun" and not shutil.which("mpirun"):
            return "mpirun is required but was not found in PATH"
        for part in config.command:
            if part.startswith(str(MC_ROOT)) and not Path(part).is_file():
                return f"{solver}: missing executable {part}"
        if (
            config.requires_flow_cutter
            and not (MC_ROOT / "flow_cutter_pace17").is_file()
        ):
            return "sharpSAT-td requires MC_BINS/flow_cutter_pace17"
    return None


def write_config(
    path: Path,
    run_id: str,
    cases: list[dict[str, str]],
    selected_solvers: list[str],
    selected_encodings: list[str],
    timeout: int,
    memory_gb: int,
    mpi_procs: int,
    cpu_slots: int = 0,
) -> None:
    previous = {}
    if path.is_file():
        try:
            previous = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            previous = {}
    config = {
        "run_id": previous.get("run_id", run_id),
        "created_at": previous.get("created_at", now_iso()),
        "updated_at": now_iso(),
        "cases": len(cases),
        "solvers": selected_solvers,
        "encodings": selected_encodings,
        "groups": [] if cpu_slots else [
            {
                "name": group_label(index, members),
                "solvers": members,
                "concurrency": min(
                    len(members), GROUP_CONCURRENCY[index - 1]
                ),
            }
            for index, members in selected_groups(selected_solvers)
        ],
        "cpu_slots": cpu_slots,
        "max_mpi_jobs": mpi_capacity(cpu_slots, mpi_procs) if cpu_slots else 1,
        "group_execution": "parallel" if cpu_slots else "sequential",
        "encoding_execution_per_solver": "parallel" if cpu_slots else "sequential",
        "python_processes": 1,
        "timeout_s": timeout,
        "memory_gb_per_process": memory_gb,
        "mpi_procs": mpi_procs,
        "cnf_storage": "Linux memfd",
        "solver_commands": {
            solver: command_template(solver, mpi_procs)
            for solver in selected_solvers
        },
        "best_rule": "minimum successful solver time across selected encodings",
    }
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_text(
        json.dumps(config, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )
    os.replace(temporary, path)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--solver",
        action="append",
        choices=("all", *SOLVER_ORDER),
        help="solver to run; may be repeated; default runs all seven counters",
    )
    parser.add_argument(
        "--encoding",
        action="append",
        choices=("all", *ENCODINGS),
        help="CNF encoding to run; may be repeated; default runs all four",
    )
    parser.add_argument("--case-file", type=Path)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--timeout", type=int, default=1500)
    parser.add_argument(
        "--memory-gb",
        type=int,
        default=DEFAULT_MEMORY_GB,
        help="per-process address-space limit; 0 disables the limit",
    )
    parser.add_argument(
        "--mpi-procs",
        type=int,
        default=DEFAULT_MPI_PROCS,
        help="mpirun -np value for DeMoniaC and DisCount",
    )
    parser.add_argument("--stop-grace-s", type=float, default=5.0)
    parser.add_argument("--cpu-slots", type=int, default=0,
                        help="parallel CPU budget, 0 keeps original sequential groups")
    parser.add_argument("--limit", type=int, default=0)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument(
        "--resume",
        "--rusume",
        dest="resume",
        action="store_true",
        help="resume missing instance/solver/encoding rows from --output-dir",
    )
    args = parser.parse_args()

    if args.timeout < 1:
        parser.error("--timeout must be >= 1")
    if args.memory_gb < 0:
        parser.error("--memory-gb must be >= 0")
    if args.mpi_procs < 1:
        parser.error("--mpi-procs must be >= 1")
    if args.stop_grace_s < 0:
        parser.error("--stop-grace-s must be >= 0")
    if args.resume and args.output_dir is None:
        parser.error("--resume requires --output-dir")

    requested_solvers = args.solver or ["all"]
    selected_solvers = (
        list(SOLVER_ORDER)
        if "all" in requested_solvers
        else list(dict.fromkeys(requested_solvers))
    )
    requested_encodings = args.encoding or ["all"]
    selected_encodings = (
        list(ENCODINGS)
        if "all" in requested_encodings
        else list(dict.fromkeys(requested_encodings))
    )
    if args.cpu_slots < 0 or args.cpu_slots > len(os.sched_getaffinity(0)):
        parser.error("CPU budget outside available CPU affinity")
    if args.cpu_slots and args.cpu_slots < args.mpi_procs and any(
            SOLVERS[s].command[0] == "mpirun" for s in selected_solvers):
        parser.error("CPU budget must cover at least one MPI job")
    error = validate_solvers(selected_solvers)
    if error:
        parser.error(error)
    try:
        cases = select_cases(args.case_file, args.limit)
    except (OSError, ValueError) as case_error:
        parser.error(str(case_error))

    run_id = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_dir = (
        args.output_dir
        or DEFAULT_RESULTS / f"rome3_counters_{run_id}"
    ).resolve()
    groups = selected_groups(selected_solvers)

    print(
        f"instances={len(cases)} solvers={len(selected_solvers)} "
        f"encodings={len(selected_encodings)} python_processes=1 "
        f"memory_gb_per_process={args.memory_gb} mpi_procs={args.mpi_procs}"
    )
    if args.cpu_slots:
        print(f"parallel cpu_slots={args.cpu_slots} max_mpi_jobs={mpi_capacity(args.cpu_slots, args.mpi_procs)}")
    for index, members in ([] if args.cpu_slots else groups):
        concurrency = min(len(members), GROUP_CONCURRENCY[index - 1])
        print(
            f"group {group_label(index, members)}: {', '.join(members)} "
            f"(concurrency={concurrency})"
        )
    print("encodings: " + ", ".join(selected_encodings))
    if args.dry_run:
        for case in cases:
            print(f"{case['instance']}: {case['path']}")
        print(f"output: {output_dir}")
        return 0

    output_dir.mkdir(parents=True, exist_ok=True)
    result_names = ("runs.csv", "mc_runs.csv", "mc_best.csv", "mc_summary.csv")
    existing = list(output_dir.glob("runs_*.csv"))
    existing.extend(
        output_dir / name for name in result_names if (output_dir / name).is_file()
    )
    if not args.resume and existing:
        parser.error(
            f"output directory already contains model-counter results: {output_dir}; "
            "use a new directory or --resume"
        )

    apply_parent_memory_limit(args.memory_gb)
    try:
        store = RunStore(output_dir, run_id, args.resume)
    except (OSError, ValueError) as store_error:
        parser.error(str(store_error))
    write_config(
        output_dir / "config.json",
        run_id,
        cases,
        selected_solvers,
        selected_encodings,
        args.timeout,
        args.memory_gb,
        args.mpi_procs,
        args.cpu_slots,
    )

    previous_handlers = {
        signal.SIGINT: signal.getsignal(signal.SIGINT),
        signal.SIGTERM: signal.getsignal(signal.SIGTERM),
    }
    signal.signal(signal.SIGINT, handle_stop_signal)
    signal.signal(signal.SIGTERM, handle_stop_signal)
    atexit.register(interrupt_active_processes, 1.0)
    try:
        run_experiment(
            cases,
            selected_solvers,
            selected_encodings,
            store,
            args.timeout,
            args.memory_gb,
            args.mpi_procs,
            args.stop_grace_s,
            args.cpu_slots,
        )
    except (KeyboardInterrupt, ExperimentInterrupted):
        STOP_REQUESTED.set()
        interrupt_active_processes(args.stop_grace_s)
        print(
            "[experiment] interrupted; completed rows are retained and "
            "--resume will continue missing rows",
            file=sys.stderr,
            flush=True,
        )
        return 130
    finally:
        atexit.unregister(interrupt_active_processes)
        signal.signal(signal.SIGINT, previous_handlers[signal.SIGINT])
        signal.signal(signal.SIGTERM, previous_handlers[signal.SIGTERM])

    combined_path = store.write_combined()
    best_rows, summary = aggregate(
        list(store.rows.values()),
        selected_solvers,
        selected_encodings,
    )
    best_path = output_dir / "mc_best.csv"
    summary_path = output_dir / "mc_summary.csv"
    _write_rows_atomic(best_path, BEST_FIELDS, best_rows)
    _write_rows_atomic(summary_path, SUMMARY_FIELDS, summary)
    print(f"raw results: {combined_path}")
    print(f"per-solver results: {output_dir}/runs_<solver>.csv")
    print(f"best results: {best_path}")
    print(f"summary: {summary_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
