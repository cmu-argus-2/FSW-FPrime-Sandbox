#!/usr/bin/env python3
"""Flash and RAM used by a deployment, split into its tasks, F Prime overhead and the platform.

Usage:
    python3 scripts/ram_report.py BUILD_DIR [--heap-peak B] [--stacks-peak B]
                                            [--eps-stack-unused B] [--adcs-stack-unused B]

BUILD_DIR is a Zephyr build cache, e.g. build-fprime-zephyr-EpsAdcsMin. Flash
(text + data) and static RAM (data + bss), both as CI counts them, are read
from its zephyr.elf, so no board is needed. The runtime figures come from the
memory channels after a few minutes of running. With HeapPeakBytes it reports
RAM peak = static RAM (reserved stacks included) + heap peak. With
AllStacksPeakBytes too, and the measuring task's EpsStackUnusedBytes or
AdcsStackUnusedBytes, it also reports RAM actually touched, which counts the
stack each thread used instead of its reservation.

The tasks reported follow from the deployment's name: ADCS if it contains
"Adcs", EPS if it contains "Eps", both for Argus.

Static RAM is attributed by the instance namespace each object belongs to:

    ADCS task      Adcs::*, and Eps::coil*: the ADCS task, the IMU, and the
                   coil drivers and COIL_EN it drives (instantiated in Eps,
                   which also reads them)
    EPS task       the rest of Eps::*: the EPS task and its drivers
    Core           Base::*        rate groups, time, events, telemetry, downlink
    Ground         Ground::*      uplink and command dispatcher
    Buses          Board::*       I2C bus drivers
    Platform       everything else: Zephyr (kernel, USB stack, main, idle and
                   interrupt stacks), libc, and F Prime's own runtime statics

Each F Prime thread's stack slot (CONFIG_DYNAMIC_THREAD_STACK_SIZE bytes from
Zephyr's dynamic thread pool) is attributed to the instance that owns it.
Pool slots no instance uses are listed as spare.

Flash is attributed by type rather than instance, since one copy of a
component's code serves all its instances. A code or constant symbol belongs
to a task when it is in a type declared under that task's directories (see
TASK_DIRS): the ADCS task, the IMU and the coil driver for ADCS; the EPS
task, power monitor, fuel gauge and heaters for EPS. F Prime's framework
(Fw, Svc, Os, Drv, fprime-zephyr) and the topology are "F Prime"; the rest,
including literals and padding the linker does not name, is "Platform".
"""

import argparse
import json
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SRAM_BYTES = 520 * 1024
FLASH_BYTES = 3 * 1024 * 1024

ADCS = "ADCS task"
EPS = "EPS task"
CORE = "Core (Base)"
GROUND = "Ground"
BUSES = "Buses (Board)"
FPRIME = "F Prime (framework, topology)"
PLATFORM = "Platform"

# Static RAM: instance namespace -> owner. ADCS comes first so the coil
# drivers in Eps go to it.
RAM_TASK_PATTERNS = {
    ADCS: r"^(Adcs::|\w+::ConfigObjects::Adcs_|Eps::coil|\w+::ConfigObjects::Eps_coil)",
    EPS: r"^(Eps::|\w+::ConfigObjects::Eps_)",
}
RAM_OVERHEAD_PATTERNS = [
    (CORE, r"^(Base::|\w+::ConfigObjects::Base_)"),
    (GROUND, r"^(Ground::|\w+::ConfigObjects::Ground_)"),
    (BUSES, r"^(Board::|\w+::ConfigObjects::Board_)"),
]

# Flash: the directories whose types make up each task
TASK_DIRS = {
    ADCS: ["project/Tasks/AdcsManager", "project/Drivers/BMX160", "project/Drivers/DRV8235"],
    EPS: [
        "project/Tasks/EpsManager",
        "project/Drivers/ADM1176",
        "project/Drivers/MAX17205",
        "project/Drivers/BatteryHeaters",
    ],
}
FPRIME_CODE = r"^(Fw|Svc|Os|Drv|Zephyr|Base|Ground|Board|Adcs|Eps)::"

# Statically allocated thread stacks (K_THREAD_STACK_DEFINE and friends):
# F Prime's dynamic thread pool, and Zephyr's main, idle, work queue and USB
# threads. The interrupt stack is not a thread's, and stays static.
THREAD_STACK = re.compile(r"(_stack|_stacks|_stack_\d+)$")
NOT_THREAD_STACK = {"z_interrupt_stacks"}


def cache_value(build: Path, key: str) -> str:
    for line in (build / "CMakeCache.txt").read_text().splitlines():
        if line.startswith(key + ":"):
            return line.split("=", 1)[1]
    sys.exit(f"{key} not found in {build}/CMakeCache.txt")


def kconfig(build: Path, key: str) -> int:
    m = re.search(rf"^{key}=(\d+)$", (build / "zephyr" / ".config").read_text(), re.M)
    if not m:
        sys.exit(f"{key} not found in {build}/zephyr/.config")
    return int(m.group(1))


def tasks_of(deployment: str):
    tasks = []
    if "Adcs" in deployment or deployment == "Argus":
        tasks.append(ADCS)
    if "Eps" in deployment or deployment == "Argus" or not tasks:
        tasks.append(EPS)
    return tasks


def ram_owner(name: str, tasks) -> str:
    for task in (ADCS, EPS):
        if task in tasks and re.search(RAM_TASK_PATTERNS[task], name):
            return task
    for label, rx in RAM_OVERHEAD_PATTERNS:
        if re.search(rx, name):
            return label
    return PLATFORM


def task_types(tasks):
    """Type name -> task, for every component, port, struct, enum and array
    the tasks' directories declare, and every namespace their headers open."""
    owner = {}
    for task in tasks:
        for d in TASK_DIRS[task]:
            for path in (REPO / d).rglob("*"):
                if "test" in path.parts or not path.is_file():
                    continue
                if path.suffix == ".fpp":
                    rx = r"\b(?:component|port|struct|enum|array)\s+(\w+)"
                elif path.suffix == ".hpp":
                    rx = r"\bnamespace\s+(\w+)\s*\{"
                else:
                    continue
                for name in re.findall(rx, path.read_text()):
                    if name != "project":
                        owner.setdefault(name, task)
    return owner


def flash_owner(name: str, types, tasks) -> str:
    # A symbol in a project:: type, e.g. "project::AdcsManager::run_handler",
    # "vtable for project::ImuVector", "project::AdcsManagerComponentBase::..."
    for ident in re.findall(r"project::(\w+)", name):
        # Generated port classes wrap the port type: InputImuVectorReadPort
        ident = re.sub(r"^(?:Input|Output)(\w+)Port$", r"\1", ident)
        if ident in types:
            return types[ident]
        for type_name, task in types.items():
            if ident.startswith(type_name):
                return task
    bare = re.sub(r"^(vtable|typeinfo|typeinfo name|non-virtual thunk to|guard variable) for ", "", name)
    if re.search(FPRIME_CODE, bare) or "project::" in bare or re.search(r"^\w+Min::|^Argus::|^\w+Bench::", bare):
        return FPRIME
    return PLATFORM


def tools(build: Path):
    nm = cache_value(build, "CMAKE_NM")
    size_tool = str(Path(nm).with_name(Path(nm).name.replace("-nm", "-size")))
    return nm, size_tool


def section_totals(size_tool: str, elf: Path):
    # Berkeley-format size, exactly as the CI size report computes it.
    # Zephyr's no-init sections, which hold the thread stacks, count as bss.
    last = subprocess.run([size_tool, str(elf)], capture_output=True, text=True, check=True).stdout.splitlines()[-1]
    text, data, bss = (int(x) for x in last.split()[:3])
    return text, data, bss


def symbols(nm: str, elf: Path):
    out = subprocess.run([nm, "-S", "-C", "-t", "d", str(elf)], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        parts = line.split(None, 3)
        if len(parts) == 4:
            yield parts[2], int(parts[1]), parts[3]


def static_ram(nm: str, elf: Path, tasks):
    """Symbol bytes per owner (thread pool kept apart), and the bytes of
    every statically allocated thread stack."""
    owners = Counter()
    pool = 0
    thread_stacks = 0
    for kind, size, name in symbols(nm, elf):
        if kind not in "bBdD":
            continue
        if THREAD_STACK.search(name) and name not in NOT_THREAD_STACK:
            thread_stacks += size
        if name == "dynamic_stack":
            pool += size
        else:
            owners[ram_owner(name, tasks)] += size
    return owners, pool, thread_stacks


def flash(nm: str, elf: Path, tasks):
    """Code and constant bytes per owner, and initialized data (copied from
    flash at boot) per owner."""
    types = task_types(tasks)
    code = Counter()
    for kind, size, name in symbols(nm, elf):
        if kind in "tTrRwW":
            code[flash_owner(name, types, tasks)] += size
        elif kind in "dD":
            # Initialized data has its initial values stored in flash. It is
            # an instance object, so it goes to its instance's owner.
            owner = ram_owner(name, tasks)
            code[owner if owner in tasks else (FPRIME if owner in (CORE, GROUND, BUSES) else PLATFORM)] += size
    return code


def active_instances(build: Path, deployment: str):
    """Instances whose thread startTasks() starts, e.g. ['Base::rateGroup_1Hz', ...]."""
    ac = build / "project" / "Deployments" / deployment / "Top" / f"{deployment}TopologyAc.cpp"
    text = ac.read_text()
    body = text[text.index("startTasks("):]
    body = body[: body.index("\n  }\n")]
    # Active instances are started with arguments; passive ones with start().
    return re.findall(r"^\s*([A-Za-z_]\w*::\w+)\.start\(\s*$", body, re.M)


def check_packetizer(build: Path, deployment: str):
    cfg = REPO / "project" / "Deployments" / deployment / "config" / "TlmPacketizerCfg.hpp"
    if not cfg.exists():
        cfg = REPO / "project" / "config" / "TlmPacketizerCfg.hpp"
    text = cfg.read_text()
    limit = {k: int(re.search(rf"{k}\s*=\s*(\d+)", text).group(1)) for k in ("MAX_PACKETIZER_PACKETS", "MAX_PACKETIZER_CHANNELS")}
    dictionary = build / "project" / "Deployments" / deployment / "Top" / f"{deployment}TopologyDictionary.json"
    d = json.loads(dictionary.read_text())
    channels = len(d["telemetryChannels"])
    packets = sum(len(s["members"]) for s in d.get("telemetryPacketSets", []))
    lines = [f"Packetizer limits ({cfg.relative_to(REPO)}): {packets}/{limit['MAX_PACKETIZER_PACKETS']} packets, "
             f"{channels}/{limit['MAX_PACKETIZER_CHANNELS']} channels"]
    if packets > limit["MAX_PACKETIZER_PACKETS"] or channels > limit["MAX_PACKETIZER_CHANNELS"]:
        lines.append("  ERROR: over a limit, so the deployment will assert at boot. Raise the limits.")
    return lines


def row(label: str, value: int, of: int, note: str = "") -> str:
    return f"  {label:<36}{value:>9,} B  {value * 100 / of:5.1f} %  {note}".rstrip()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build", type=Path, help="Zephyr build cache, e.g. build-fprime-zephyr-EpsAdcsMin")
    ap.add_argument("--heap-peak", type=int, help="HeapPeakBytes from the board")
    ap.add_argument("--stacks-peak", type=int, help="AllStacksPeakBytes from the board")
    ap.add_argument("--eps-stack-unused", type=int, help="EpsStackUnusedBytes from the board")
    ap.add_argument("--adcs-stack-unused", type=int, help="AdcsStackUnusedBytes from the board")
    args = ap.parse_args()

    build = args.build.resolve()
    elf = build / "zephyr" / "zephyr.elf"
    deployment = cache_value(build, "ARGUS_DEPLOYMENT")
    tasks = tasks_of(deployment)
    nm, size_tool = tools(build)
    text, data, bss = section_totals(size_tool, elf)
    flash_total = text + data
    ram_total = data + bss

    owners, pool, thread_stacks = static_ram(nm, elf, tasks)
    slot = kconfig(build, "CONFIG_DYNAMIC_THREAD_STACK_SIZE")
    actives = active_instances(build, deployment)
    stacks = Counter()
    for inst in actives:
        stacks[ram_owner(inst + "::", tasks)] += slot
    spare = pool - slot * len(actives)

    print(f"{deployment}: {elf.relative_to(REPO) if elf.is_relative_to(REPO) else elf}")
    print(f"Tasks: {', '.join(tasks)}")
    print()

    # --- Flash ---------------------------------------------------------------
    code = flash(nm, elf, tasks)
    print("Flash (text + data, as CI counts it):")
    for label in tasks + [FPRIME]:
        print(row(label, code[label], FLASH_BYTES))
    named = sum(code[label] for label in tasks + [FPRIME])
    print(row("Platform, literals, padding", flash_total - named, FLASH_BYTES))
    print(row("Total", flash_total, FLASH_BYTES))
    print()

    # --- Static RAM ----------------------------------------------------------
    print("Static RAM, as linked (data + bss, as CI counts it):")
    for label in tasks + [CORE, GROUND, BUSES, PLATFORM]:
        if owners[label] or stacks[label]:
            note = f"incl. {stacks[label] // slot} thread stack(s) of {slot} B" if stacks[label] else ""
            print(row(label, owners[label] + stacks[label], SRAM_BYTES, note))
    if spare:
        print(row("Spare thread pool slots", spare, SRAM_BYTES, f"{spare // slot} slot(s) no instance uses"))
    attributed = sum(owners.values()) + pool
    print(row("Padding and unnamed data", ram_total - attributed, SRAM_BYTES))
    print(row("Total", ram_total, SRAM_BYTES))
    print()

    owners_list = ", ".join(a.replace("::", ".") for a in actives)
    print(f"Threads ({len(actives)}): {owners_list}")
    for line in check_packetizer(build, deployment):
        print(line)
    print()

    task_static = {t: owners[t] + stacks[t] for t in tasks}
    fprime_static = owners[CORE] + stacks[CORE] + owners[GROUND] + stacks[GROUND]
    print("Summary (static RAM, stacks at their reserved size):")
    for t in tasks:
        print(row(t, task_static[t], SRAM_BYTES))
    if len(tasks) > 1:
        print(row("Both tasks", sum(task_static.values()), SRAM_BYTES))
    print(row("F Prime overhead (Base + Ground)", fprime_static, SRAM_BYTES))
    print(row("Platform, buses, spare, padding", ram_total - sum(task_static.values()) - fprime_static, SRAM_BYTES))
    print()

    # --- Runtime RAM -----------------------------------------------------------
    # RAM peak = static RAM (which already holds every thread stack at its
    # reserved size) + heap peak: everything the image has claimed at its
    # peak, so never below static RAM. "Touched" counts only the stack
    # actually used instead of the reserved stacks, to show the headroom.
    peak = None
    touched = None
    if args.heap_peak is not None:
        print("RAM peak (static + heap):")
        peak = ram_total + args.heap_peak
        print(row("Static RAM, reserved stacks included", ram_total, SRAM_BYTES))
        print(row("+ heap peak", args.heap_peak, SRAM_BYTES, "HeapPeakBytes: mostly Base's queues"))
        print(row("RAM peak", peak, SRAM_BYTES))
        print()
    if args.stacks_peak is not None:
        print("RAM actually touched (stacks at the depth they reached):")
        touched = ram_total - thread_stacks + args.stacks_peak + (args.heap_peak or 0)
        print(row("Static, minus reserved thread stacks", ram_total - thread_stacks, SRAM_BYTES,
                  f"{thread_stacks:,} B of stacks, every thread"))
        print(row("+ stack actually used, all threads", args.stacks_peak, SRAM_BYTES, "AllStacksPeakBytes"))
        if args.heap_peak is not None:
            print(row("+ heap peak", args.heap_peak, SRAM_BYTES, "HeapPeakBytes"))
        print(row("RAM touched", touched, SRAM_BYTES))
        for task, unused in ((EPS, args.eps_stack_unused), (ADCS, args.adcs_stack_unused)):
            if task in tasks and unused is not None:
                task_used = owners[task] + (slot - unused)
                print(row(f"of which {task}", task_used, SRAM_BYTES, "its statics + its thread's peak stack"))
        print()

    key = {ADCS: "adcs", EPS: "eps"}
    print(f"BENCH,fprime,memory,flash,{deployment},total,{flash_total},B,1")
    for t in tasks:
        print(f"BENCH,fprime,memory,flash,{deployment},{key[t]},{code[t]},B,1")
    print(f"BENCH,fprime,memory,static_ram,{deployment},total,{ram_total},B,1")
    for t in tasks:
        print(f"BENCH,fprime,memory,static_ram,{deployment},{key[t]},{task_static[t]},B,1")
    print(f"BENCH,fprime,memory,static_ram,{deployment},fprime_overhead,{fprime_static},B,1")
    if peak is not None:
        print(f"BENCH,fprime,memory,ram_peak,{deployment},total,{peak},B,1")
        for t in tasks:
            # A task's share of the heap is not measured, so its peak is its
            # static RAM
            print(f"BENCH,fprime,memory,ram_peak,{deployment},{key[t]},{task_static[t]},B,1")
    if touched is not None:
        print(f"BENCH,fprime,memory,ram_touched,{deployment},total,{touched},B,1")


if __name__ == "__main__":
    main()
