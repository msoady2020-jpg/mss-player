#!/usr/bin/env python3
"""Three gates against the failure class that cost this project an evening.

Every one of these exists because a proof looked green and was not:

1. A proof that writes nowhere. Evidence written only to the diagnostic log
   never reached the artifact, so a "proved" claim rested on a comment. Every
   proof mode must also write a file into its own output directory.

2. A check that cannot fail. A count of zero before and zero after reads as
   success while proving nothing, so every count comparison in CI must assert
   a positive control.

3. A test that inherits its starting state. A proof whose starting mode or
   position depends on whatever ran before it is testing the sequence, not the
   thing.

Exit code 1 on any violation. Run from the repository root.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
failures = []


def read(path):
    try:
        return (ROOT / path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def gate_proofs_write_files():
    """Every run*Proof function that notes evidence must also write a file."""
    source = read("src/app/ui/MainWindow.cpp")
    if not source:
        failures.append("gate 1: src/app/ui/MainWindow.cpp is missing")
        return
    for match in re.finditer(r"void MainWindow::(run\w*Proof)\s*\(", source):
        name = match.group(1)
        start = match.end()
        depth = 1
        index = start
        while index < len(source) and depth > 0:
            if source[index] == "{":
                depth += 1
            elif source[index] == "}":
                depth -= 1
            index += 1
        body = source[start:index]
        notes = body.count("mss::diag::note") + body.count("note(")
        writes = body.count("QFile") + body.count("Set-Content")
        if notes and not writes:
            failures.append(
                f"gate 1: {name} notes evidence but writes no file - the log is not an artifact"
            )


def gate_checks_can_fail():
    """Every count comparison in CI needs a positive control."""
    workflow = read(".github/workflows/windows.yml")
    if not workflow:
        failures.append("gate 2: the workflow is missing")
        return
    for line in workflow.splitlines():
        stripped = line.strip()
        if re.search(r"-ne\s+\$", stripped) and "whats-new" in stripped:
            if "lt 1" not in workflow and "eq 0" not in workflow:
                failures.append(
                    "gate 2: the whats-new count is compared without a positive control - "
                    "zero before and zero after passes and proves nothing"
                )
    # Any step that writes a count file must also be able to fail on zero.
    if "whats-new-count.txt" in workflow:
        block_start = workflow.find("whats-new-count.txt")
        window = workflow[max(0, block_start - 4000):block_start + 2000]
        if "-lt 1" not in window and "eq 0" not in window:
            failures.append(
                "gate 2: whats-new-count.txt is written but nothing fails when the count is zero"
            )


def gate_tests_set_their_own_state():
    """A proof must set the state it depends on before it measures."""
    source = read("src/app/ui/MainWindow.cpp")
    if not source:
        return
    swap_start = source.find("void MainWindow::runShaderSwapProof")
    if swap_start < 0:
        return
    body = source[swap_start:swap_start + 4000]
    if "shaderMode = " not in body:
        failures.append(
            "gate 3: runShaderSwapProof does not set a known shader mode - it inherits "
            "whatever the previous proof left behind"
        )


def main():
    gate_proofs_write_files()
    gate_checks_can_fail()
    gate_tests_set_their_own_state()
    if failures:
        for failure in failures:
            print("FAIL", failure)
        return 1
    print("gates: 3 passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
