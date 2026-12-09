#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Automated repository security, AI-smuggling Unicode, PII, and CI policy checks."""

from pathlib import Path
import re
import sys


ROOT_TEXT_FILES = (
    "README.md",
    "INSTALL.md",
    "COMPATIBILITY.md",
    "CHANGELOG.md",
    "CONTRIBUTING.md",
    "SECURITY.md",
    "AGENTS.md",
    "llms.txt",
    "CMakeLists.txt",
    "Messages.sh",
    "flake.nix",
    ".gitignore",
)

SCAN_DIRS = (
    "src",
    "tests",
    "tools",
    "docs",
    "packaging",
    "debian",
    "po",
    ".github",
    ".copr",
    "release-notes",
    "assets",
)

BINARY_SUFFIXES = {
    ".png",
    ".jpg",
    ".jpeg",
    ".gif",
    ".ico",
    ".mo",
    ".rpm",
    ".deb",
    ".zst",
    ".so",
    ".o",
}

DANGEROUS_RANGES = (
    (0x202A, 0x202E, "BiDi embedding/override"),
    (0x2066, 0x2069, "BiDi isolate"),
    (0x061C, 0x061C, "Arabic letter mark"),
    (0x200B, 0x200F, "Zero-width / LRM / RLM"),
    (0x2060, 0x2064, "Word joiner / invisible operator"),
    (0xE0000, 0xE007F, "Unicode Tags (AI prompt smuggling)"),
    (0xE0100, 0xE01EF, "Variation Selectors Supplement"),
)

LOCAL_PATH_RE = re.compile(
    r"(?:" + r"/ho" + r"me/" + r"|" + r"/Use" + r"rs/" + r")[A-Za-z0-9._-]+"
)

SECRET_RE = re.compile(
    r"(?:"
    + r"-----BEGIN [A-Z ]*PRIVATE " + r"KEY-----"
    + r"|" + r"gh" + r"p_[A-Za-z0-9]{20,}"
    + r"|" + r"github_" + r"pat_[A-Za-z0-9_]{20,}"
    + r"|" + r"AK" + r"IA[0-9A-Z]{16}"
    + r"|" + r"s" + r"k-[A-Za-z0-9]{20,}"
    + r")"
)

FORBIDDEN_SRC_TOKENS = (
    "QNetwork" + "AccessManager",
    "QTcp" + "Socket",
    "QUdp" + "Socket",
    "QSsl" + "Socket",
    "QProcess::start" + "Command",
    "std::sys" + "tem",
    "pop" + "en(",
    "curl_easy_" + "init",
    "/bin/" + "sh",
)

SRC_TEXT_SUFFIXES = {".cpp", ".h", ".frag", ".vert", ".ui"}

WORKFLOW_USES_RE = re.compile(r"^\s*(?:-\s*)?uses:\s*([^\s#]+)")
WORKFLOW_PINNED_RE = re.compile(r"^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)?@[0-9a-f]{40}$")


def iter_repo_files(source_root: Path) -> list[Path]:
    collected: list[Path] = []
    for name in ROOT_TEXT_FILES:
        candidate = source_root / name
        if candidate.is_file():
            collected.append(candidate)
    for rel_dir in SCAN_DIRS:
        base = source_root / rel_dir
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file():
                continue
            if "__pycache__" in path.parts or ".git" in path.parts:
                continue
            if path.suffix.lower() in BINARY_SUFFIXES:
                continue
            collected.append(path)
    return collected


def check_text_file(path: Path, rel: str) -> None:
    try:
        text = path.read_bytes().decode("utf-8")
    except UnicodeDecodeError as exc:
        raise AssertionError(f"Non-UTF-8 text file {rel}: {exc}") from exc

    for lineno, line in enumerate(text.splitlines(), 1):
        for col, ch in enumerate(line, 1):
            cp = ord(ch)
            assert cp != 0x1B, f"Raw ANSI ESC byte in {rel}:{lineno}:{col}"
            assert not (cp == 0xFEFF and not (lineno == 1 and col == 1)), (
                f"Mid-file UTF-8 BOM U+FEFF in {rel}:{lineno}:{col}"
            )
            for low, high, label in DANGEROUS_RANGES:
                assert not (low <= cp <= high), (
                    f"Forbidden {label} U+{cp:04X} in {rel}:{lineno}:{col}"
                )
        path_match = LOCAL_PATH_RE.search(line)
        assert path_match is None, (
            f"Local home-directory path leak {path_match.group(0)!r} in {rel}:{lineno}"
        )
        secret_match = SECRET_RE.search(line)
        assert secret_match is None, (
            f"Secret/token-like literal detected in {rel}:{lineno}"
        )


def check_src_invariants(path: Path, rel: str) -> None:
    if path.suffix.lower() not in SRC_TEXT_SUFFIXES:
        return
    text = path.read_text(encoding="utf-8")
    for token in FORBIDDEN_SRC_TOKENS:
        assert token not in text, (
            f"Forbidden network/shell token {token!r} found in runtime source {rel}"
        )


def check_workflows(source_root: Path) -> None:
    wf_dir = source_root / ".github" / "workflows"
    if not wf_dir.is_dir():
        return
    workflows = sorted(wf_dir.glob("*.yml")) + sorted(wf_dir.glob("*.yaml"))
    assert workflows, "Expected at least one GitHub Actions workflow under .github/workflows/"
    for wf in workflows:
        rel = wf.relative_to(source_root).as_posix()
        text = wf.read_text(encoding="utf-8")
        assert "pull_request_target" not in text, (
            f"Forbidden pull_request_target trigger in {rel}"
        )
        assert re.search(r"(?m)^\s*permissions:", text) is not None, (
            f"Workflow {rel} must declare explicit permissions:"
        )
        uses_count = 0
        for lineno, line in enumerate(text.splitlines(), 1):
            m = WORKFLOW_USES_RE.match(line)
            if not m:
                continue
            target = m.group(1)
            if target.startswith("./"):
                continue
            uses_count += 1
            assert WORKFLOW_PINNED_RE.match(target), (
                f"Action {target!r} in {rel}:{lineno} must be pinned to a 40-hex commit SHA"
            )
        assert uses_count > 0, f"Expected pinned uses: actions in {rel}"


def main() -> int:
    source_root = Path(sys.argv[1]).resolve()
    files = iter_repo_files(source_root)
    assert files, f"No source files discovered under {source_root}"

    for path in files:
        rel = path.relative_to(source_root).as_posix()
        check_text_file(path, rel)
        if rel.startswith("src/"):
            check_src_invariants(path, rel)

    check_workflows(source_root)
    print(f"adaptive cursor repository hygiene checks passed ({len(files)} files verified)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
