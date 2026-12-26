# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
"""Compare direct dependency declarations with the repository's public register."""

import argparse
from collections import defaultdict
import csv
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import urlsplit

FIELDS = "scope,source,revision,license,evidence,review"
DELIVERY = {"runtime", "ship", "commercial"}
DEVELOPMENT = {"ci", "docs", "test", "tool", "build"}
SHA = re.compile(r"[0-9a-f]{40}")
HOST_LABEL = re.compile(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?")
ACTION = re.compile(r"""^\s*(?:-\s*)?uses:\s*(['"]?)([^\s'"#]+)\1\s*(?:#.*)?$""")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def git(path, *args):
    return subprocess.check_output(["git", *args], cwd=path).decode("utf-8")


def valid_https(value):
    """Check HTTPS syntax offline. Visibility and content need manual review."""
    if re.search(r"[\s\x00-\x1f\x7f\\]", value):
        return False
    try:
        url = urlsplit(value)
        if not url.netloc.isascii():
            return False
        host = (url.hostname or "").removesuffix(".")
        port = url.port
    except ValueError:
        return False
    if url.scheme != "https" or url.username is not None or url.netloc.endswith(":"):
        return False
    return (port != 0 and len(host) <= 253
            and all(HOST_LABEL.fullmatch(part) for part in host.split(".")))


def source_key(url):
    # A checkout URL and a uses: reference can name the same GitHub repo.
    if not re.fullmatch(r"https://github\.com(?::[0-9]+)?/[\w.-]+/[\w.-]+/?", url, re.I):
        return url
    parts = urlsplit(url)
    port = "" if parts.port in (None, 443) else f":{parts.port}"
    path = parts.path.rstrip("/").lower().removesuffix(".git")
    return f"https://github.com{port}{path}"


def valid_license(value):
    """Check identifier shape and common placeholders, not legal compatibility."""
    placeholders = {"NONE", "UNKNOWN", "NOASSERTION", "TBD", "NA", "UNLICENSED",
                    "PENDING", "DENIED", "REJECTED", "PLACEHOLDER", "NOLICENSE",
                    "NOTLICENSED", "UNKNOWNLICENSE"}
    depth = 0
    expect = "license"
    for token in re.findall(r"[()]|[^\s()]+", value):
        if token == "(" and expect == "license":
            depth += 1
        elif token == ")" and depth and expect in {"operator", "after-license"}:
            depth -= 1
            expect = "operator"
        elif token in {"AND", "OR"} and expect in {"operator", "after-license"}:
            expect = "license"
        elif token == "WITH" and expect == "after-license":
            expect = "exception"
        elif expect in {"license", "exception"}:
            if (not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9.-]*\+?", token)
                    or not re.search("[A-Za-z]", token)
                    or token.upper() in {"AND", "OR", "WITH"}
                    or re.sub(r"[.+-]", "", token.upper()) in placeholders
                    or token.rstrip("+").lower() == "licenseref-"):
                return False
            expect = "after-license" if expect == "license" else "operator"
        else:
            return False
    return depth == 0 and expect in {"operator", "after-license"}


def records(root):
    result = {}
    with (root / "dependencies/registry.csv").open(encoding="utf-8", newline="") as stream:
        rows = csv.reader(stream, strict=True)
        require(next(rows, []) == FIELDS.split(","), "unexpected registry header")
        for line, row in enumerate(rows, 2):
            label = f"registry.csv:{line}"
            require(len(row) == 6, f"{label}: expected six fields")
            scope, source, rev, license_id, evidence, review = (field.strip() for field in row)
            require(scope in DEVELOPMENT | DELIVERY, f"{label}: invalid scope")
            require(rev and valid_https(source) and valid_https(evidence),
                    f"{label}: provide a version and HTTPS links for source and license evidence")
            require(valid_license(license_id), f"{label}: clarify license")
            if scope in DELIVERY:
                require(valid_https(review),
                        f"{label}: review must link to a public HTTPS notice for {scope}")
            else:
                require(not review, f"{label}: leave review blank for {scope}")
            key = source_key(source), rev
            require(key not in result, f"{label}: duplicate {source} {rev}")
            result[key] = scope, license_id
    return result


def gitlinks(root, release, prefix=""):
    index = git(root, "ls-files", "--stage", "-z")
    links = {}
    for line in index.split("\0"):
        if line.startswith("160000 "):
            meta, path = line.split("\t", 1)
            links[path] = meta.split()[1]
    modules = root / ".gitmodules"
    if not modules.exists() and not links:
        return
    config = git(root, "config", "--file", ".gitmodules", "--list", "-z")
    entries = {}
    for item in config.split("\0"):
        if item.startswith("submodule."):
            key, value = item.split("\n", 1)
            name, field = key.rsplit(".", 1)
            entry = entries.setdefault(name, {})
            require(field not in entry, f"duplicate {key}")
            entry[field] = value
    require(len(links) == len(entries) and
            set(links) == {v.get("path") for v in entries.values()},
            f"{prefix}.gitmodules differs from indexed Git links")
    for entry in entries.values():
        path = entry["path"]
        child = root / path
        yield ("git", prefix + path, entry.get("url", "")), links[path]
        if not (child / ".git").exists():
            require(not release, f"initialize submodule {prefix}{path}")
            continue
        require(git(child, "rev-parse", "HEAD").strip() == links[path],
                f"checkout differs from index: {prefix}{path}")
        if release:
            require(not git(child, "status", "--porcelain").strip(),
                    f"modified submodule: {prefix}{path}")
        yield from gitlinks(child, release, prefix + path + "/")


def requirements_file(root, path):
    """Distinguish split pip manifests from names like bsw-requirements.txt."""
    file = Path(path.lower())
    if file.suffix not in {".txt", ".in"}:
        return False
    if file.stem == "requirements" or "requirements" in file.parent.parts:
        return True
    if not re.search(r"(?:^|[-._])requirements(?:$|[-._])", file.stem):
        return False
    text = (root / path).read_text(encoding="utf-8")
    lines = [line.partition("#")[0].strip() for line in text.splitlines()]
    # Unpinned package lists must still reach the version check.
    return (all(not line or re.fullmatch(r"[\w.-]+", line) for line in lines)
            or any(re.match(r"(?:-[a-z-]|[a-zA-Z0-9][\w.-]*\s*[<=>!~@\[])", line)
                   for line in lines))


def tool_config(file):
    """Only exempt settings for known linters and formatters."""
    if sys.version_info < (3, 11):
        # Without tomllib, accept just the simple line-length settings used here.
        lines = (line.partition("#")[0].strip()
                 for line in file.read_text(encoding="utf-8").splitlines())
        return bool(re.fullmatch(r"(?:\[tool\.(?:ruff|black)\]\nline-length\s*=\s*\d+\n)+",
                                 "".join(line + "\n" for line in lines if line)))
    import tomllib

    try:
        data = tomllib.loads(file.read_text(encoding="utf-8"))
    except tomllib.TOMLDecodeError:
        return False
    tools = data.get("tool")
    return (set(data) == {"tool"} and isinstance(tools, dict)
            and tools.keys() <= {"ruff", "black", "isort"}
            and all(isinstance(item, dict) for item in tools.values()))


def requirements(path, text):
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        match = re.fullmatch(r"([a-zA-Z0-9][a-zA-Z0-9._-]*)==([0-9][a-zA-Z0-9.+!-]*)", line)
        require(match, f"{path}: expected name==version: {line}")
        name, version = match.groups()
        name = re.sub(r"[-_.]+", "-", name.lower())
        yield ("python", path, f"https://pypi.org/project/{name}/"), version


def actions(path, text):
    # Ignore block scalar contents, including literal shell commands.
    block = None
    action_column = None
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        indent = len(line) - len(line.lstrip())
        require(action_column is None or indent <= action_column,
                f"{path}: use a standalone uses: line")
        action_column = None
        if block is not None and indent > block:
            continue
        block = None
        scalar = re.match(r"^(\s*(?:-\s+)?)([\w.-]+):\s*[|>][+\d-]*\s*(?:#.*)?$", line)
        if scalar:
            require(scalar[2] != "uses", f"{path}: use a standalone uses: line")
            block = len(scalar[1])
            continue
        if not re.match(r"""^\s*(?:-\s+)?["']?uses["']?\s*:""", line):
            # Reject a flow mapping rather than silently dropping an inline action.
            if re.match(r"^\s*(?:-\s+|[\w.-]+:\s*)?[{\[]", line):
                # Mask strings before dropping comments. A label may contain a literal '#'.
                flow = re.sub(r""""(?:\\.|[^"\\])*"|'(?:''|[^'])*'|#.*""",
                              lambda m: "uses" if m[0][1:-1] == "uses" else " ", line)
                require(not re.search(r"[\[,{]\s*uses\s*:", flow),
                        f"{path}: use a standalone uses: line")
            continue
        match = ACTION.fullmatch(line)
        require(match, f"{path}: use a standalone uses: line")
        action_column = line.index("uses:")
        target = match[2]
        if target.startswith("./"):
            continue
        name, _, rev = target.partition("@")
        require(re.fullmatch(r"[\w.-]+/[\w./-]+", name) and rev,
                f"{path}: unsupported action {target}")
        require(SHA.fullmatch(rev) or re.fullmatch(r"v?\d+(?:\.\d+){0,2}(?:-[\w.-]+)?", rev),
                f"{path}: expected an action version tag or commit SHA")
        yield ("action", path, "https://github.com/" + name), rev


def check_cmake(text, path, warnings):
    # Exclude quoted strings, bracket literals, and line and block comments.
    commands = re.sub(r'#?\[(=*)\[.*?\]\1\]|"(?:\\.|[^"\\])*"|#[^\n]*',
                      " ", text, flags=re.S)
    if re.search(r"\b(?:FetchContent_\w+|ExternalProject_Add)\s*\("
                 r"|\bfile\s*\(\s*DOWNLOAD\b", commands, re.I):
        warnings.add(f"Review external CMake input in {path}")
    # A package lookup alone does not establish a new bundled dependency.
    for package in re.findall(r"\bfind_package\s*\(\s*([\w.+-]+)", commands, re.I):
        if package.lower() != "threads":
            print(f"Note: check use of {package} in {path}", file=sys.stderr)


def discover(root, release, warnings):
    files = git(root, "ls-files", "-z", "--cached", "--others", "--exclude-standard")
    yield from gitlinks(root, release)
    for path in sorted(set(files.split("\0")) - {""}):
        file = root / path
        name = file.name.lower()
        if requirements_file(root, path):
            yield from requirements(path, file.read_text(encoding="utf-8"))
        elif ((path.startswith(".github/workflows/") and name.endswith((".yaml", ".yml")))
              or name in {"action.yml", "action.yaml"}):
            yield from actions(path, file.read_text(encoding="utf-8"))
        elif ({"vendor", "third_party", "third-party"} & set(path.lower().split("/")[:-1])
              and not (file / ".git").exists()):
            warnings.add(f"Review vendored files under {file.parent.relative_to(root)}")
        elif name == "cmakelists.txt" or name.endswith(".cmake"):
            check_cmake(file.read_text(encoding="utf-8"), path, warnings)
        elif name in {"pyproject.toml", "pipfile", "package.json", "cargo.toml", "go.mod",
                      "conanfile.txt", "conanfile.py", "vcpkg.json", "setup.py", "setup.cfg"}:
            if name != "pyproject.toml" or not tool_config(file):
                warnings.add(f"Review unsupported manifest {path}")


def check(root, release=False):
    registry = records(root)
    warnings = set()
    delivery_sources = {source for (source, _), (scope, _) in registry.items()
                        if scope in DELIVERY}
    snapshot = []
    uses = defaultdict(set)
    for (kind, path, source), revision in discover(root, release, warnings):
        uses[source_key(source), revision].add((kind, path, source))

    for key, locations in uses.items():
        identity, rev = key
        if key not in registry:
            for kind, path, source in sorted(locations):
                message = f"{path}: unregistered {source} {rev}"
                require(identity not in delivery_sources and
                        (kind != "git" or path.startswith(("tests/", "tools/"))), message)
                warnings.add(message)
            continue

        scope, license_id = registry[key]
        if scope not in DELIVERY:
            only_ci = all(kind == "action" for kind, _, _ in locations)
            require((scope == "ci") == only_ci, f"{identity}: review use and CI scope")
            allowed = set()
            for kind, path, _ in locations:
                if kind != "git":
                    continue
                if path.startswith("tests/"):
                    allowed.add("test")
                elif path.startswith("tools/"):
                    allowed.update({"build", "tool"})
                else:
                    raise ValueError(f"{path}: review use outside tests or tools")
            require(not allowed or scope in allowed, f"{identity}: review use in tests or tools")
        for _, path, source in locations:
            snapshot.append((path, source, rev, scope, license_id))
    for source, rev in registry.keys() - uses.keys():
        warnings.add(f"Unused entry: {source} {rev}")
    for warning in sorted(warnings):
        print(f"Review: {warning}", file=sys.stderr)
    if release:
        require(not warnings, "resolve inventory differences before release")
        writer = csv.writer(sys.stdout, lineterminator="\n")
        writer.writerow(["location", "source", "revision", "scope", "license"])
        writer.writerows(sorted(set(snapshot)))
    return len(registry.keys() & uses.keys())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", action="store_true",
                        help="require a complete inventory and print declared inputs as CSV")
    options = parser.parse_args()
    try:
        count = check(Path.cwd(), options.release)
        print(f"Dependency entries matched: {count}", file=sys.stderr)
    except (OSError, ValueError, csv.Error, subprocess.CalledProcessError) as error:
        sys.exit(f"Dependency check failed: {error}")
