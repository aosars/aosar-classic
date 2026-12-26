# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
"""Offline tests. All declarations and notice links below are synthetic."""

import csv
import io
from contextlib import redirect_stderr, redirect_stdout
import subprocess
import tempfile
import unittest
from pathlib import Path

import check_dependencies as gate


class Admission(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.init_fixture(self.root)
        directory = self.root / "dependencies"
        directory.mkdir()
        self.registry = directory / "registry.csv"
        self.manifest = self.root / "requirements.txt"
        self.manifest.write_text("demo==1.0\n")
        self.row = ["docs", "https://pypi.org/project/demo/", "1.0", "MIT",
                    "https://example.org/license", ""]
        self.notice = "https://example.org/notices/demo"
        self.save(self.row)

    def save(self, *rows):
        with self.registry.open("w", newline="", encoding="utf-8") as stream:
            stream.write(gate.FIELDS + "\n")
            csv.writer(stream).writerows(rows)

    def warning_until_release(self, message):
        with redirect_stderr(io.StringIO()) as log:
            gate.check(self.root)
            self.assertIn(message, log.getvalue())
            with self.assertRaisesRegex(ValueError, "before release"):
                gate.check(self.root, release=True)

    def test_development_needs_no_form(self):
        self.assertEqual(gate.check(self.root), 1)
        self.manifest.write_text("demo==1.1\n")
        self.warning_until_release("unregistered")
        self.manifest.write_text("")
        self.warning_until_release("Unused entry")

    def test_ambiguous_license_or_duplicate(self):
        self.save(self.row, self.row)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            gate.check(self.root)
        for field, value in [(3, "UNKNOWN"), (3, ""), (4, ""), (0, "other")]:
            row = self.row.copy()
            row[field] = value
            self.save(row)
            with self.assertRaises(ValueError):
                gate.check(self.root)

    def test_delivery_requires_https_notice(self):
        for scope in gate.DELIVERY:
            for value in ("", "PR-42", "review-123", "http://example.org/notices", "https://"):
                self.save([scope, *self.row[1:5], value])
                with self.subTest(scope=scope, value=value), self.assertRaisesRegex(
                    ValueError, "HTTPS"
                ):
                    gate.check(self.root, release=True)
            self.save([scope, *self.row[1:5], self.notice])
            self.assertEqual(gate.check(self.root), 1)

    def test_https_links_in_register(self):
        for column in (1, 4, 5):
            row = ["ship", *self.row[1:5], self.notice]
            for url in ("https://example.org", "https://example.org/",
                        "https://example.org/许可",
                        "https://example.org:8443/notices?version=1#demo"):
                row[column] = url
                self.save(row)
                with self.subTest(column=column, url=url):
                    self.assertEqual(len(gate.records(self.root)), 1)
            for url in ("https://.../notice", "https://bad..host/", "https://-bad.org/n",
                        "https://example.org:/", "https://example.org:bad/n",
                        "https://example.org:65536/", "https://[bad/", "https://host/a b",
                        "https://\u212a.example.org/notices",
                        "https://user@example.org/n", "http://example.org/n"):
                row[column] = url
                self.save(row)
                with self.subTest(column=column, url=url), self.assertRaisesRegex(
                    ValueError, "registry.csv:2"
                ):
                    gate.records(self.root)

    def test_development_requires_empty_review(self):
        for scope in gate.DEVELOPMENT:
            for value in ("internal-001", self.notice):
                self.save([scope, *self.row[1:5], value])
                with self.subTest(scope=scope, value=value), self.assertRaisesRegex(
                    ValueError, "leave review blank"
                ):
                    gate.check(self.root)

    def test_delivery_rejects_placeholder_licenses(self):
        for invalid in ("-", "UNLICENSED", "N/A", "NOASSERTION", "UNKNOWN",
                        "NO LICENSE", "NOT LICENSED", "Unknown license", "N.A.", "MIT OR TBD"):
            self.save(["ship", *self.row[1:3], invalid, self.row[4], self.notice])
            with self.subTest(license=invalid), self.assertRaisesRegex(ValueError, "license"):
                gate.check(self.root, release=True)

    def test_malformed_license_expressions(self):
        for value in ("NOASSERTION+", "MIT) OR (Apache-2.0", "OR", "LicenseRef-",
                      "MIT AND", "MIT OR OR", "MIT WITH X WITH Y", "MIT ()"):
            self.save(["ship", *self.row[1:3], value, self.row[4], self.notice])
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "license"):
                gate.check(self.root, release=True)

    def test_delivery_version_change_needs_new_entry(self):
        self.save(["ship", *self.row[1:-1], self.notice])
        self.manifest.write_text("demo==2.0\n")
        with self.assertRaisesRegex(ValueError, "unregistered"):
            gate.check(self.root)

    def test_reuse_action_and_report_locations(self):
        workflows = self.root / ".github/workflows"
        workflows.mkdir(parents=True)
        for name in ("one.yml", "two.yml"):
            (workflows / name).write_text("- uses: example/demo@v7\n")
        action = ["ci", "https://github.com/example/demo", "v7", *self.row[3:]]
        self.save(self.row, action)
        with redirect_stdout(io.StringIO()) as stream:
            self.assertEqual(gate.check(self.root, release=True), 2)
        self.assertEqual(len(list(csv.DictReader(io.StringIO(stream.getvalue())))), 3)
        (workflows / "two.yml").write_text("- uses: example/demo@v8\n")
        self.warning_until_release("v8")
        (workflows / "two.yml").write_text("- uses: example/demo@main\n")
        with self.assertRaisesRegex(ValueError, "version tag"):
            gate.check(self.root)

    def test_messages_comments_and_system_threads_are_not_inputs(self):
        workflow = self.root / ".github/workflows/test.yml"
        workflow.parent.mkdir(parents=True)
        workflow.write_text(
            "steps:\n  - run: |\n      echo 'Library uses: demo'\n"
            "      uses: literal text\n  - uses: example/demo@v7\n")
        self.save(self.row, ["ci", "https://github.com/example/demo", "v7", *self.row[3:]])
        cmake = self.root / "CMakeLists.txt"
        cmake.write_text("# find_package(Example)\n#[[FetchContent_Declare(x)]]\n"
                         'message("find_package(Demo)")\nfind_package(Threads REQUIRED)\n')
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()) as log:
            self.assertEqual(gate.check(self.root, release=True), 2)
            self.assertFalse(log.getvalue())
        cmake.write_text("find_package(Example CONFIG REQUIRED)\n")
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()) as log:
            gate.check(self.root, release=True)
            self.assertIn("Note: check use of Example", log.getvalue())
        workflow.write_text("- { uses: example/demo@v7 }\n")
        with self.assertRaisesRegex(ValueError, "standalone"):
            gate.check(self.root)

    def test_inline_action_with_hash_in_label(self):
        for label in ('"Checkout #1"', "'Job #2'", "Checkout"):
            flow = f"steps: [{{name: {label}, uses: actions/checkout@v7}}]"
            with self.subTest(label=label), self.assertRaisesRegex(ValueError, "standalone"):
                list(gate.actions("build.yml", flow))
        data = 'env: {HELP: "example, uses: demo"} # {uses: sample/demo@v1}'
        self.assertEqual(list(gate.actions("build.yml", data)), [])

    def test_split_requirements_and_prose(self):
        paths = ["requirements/base.txt", "tools/requirements/dev.in",
                 "docs/requirements-dev.txt", "tests/test-requirements.txt"]
        for name in paths:
            file = self.root / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_text("demo==1.0\n")
        for name in ("bsw-requirements.txt", "requirements-summary.txt"):
            (self.root / "docs" / name).write_text(
                "Requirements\n- Report status\n[SWS] The ECU shall report status.\n")
        with redirect_stdout(io.StringIO()) as stream:
            self.assertEqual(gate.check(self.root, release=True), 1)
        rows = csv.DictReader(io.StringIO(stream.getvalue()))
        self.assertEqual({r["location"] for r in rows}, {"requirements.txt", *paths})
        (self.root / paths[-1]).write_text("demo\n")
        with self.assertRaisesRegex(ValueError, "expected name==version"):
            gate.check(self.root)
        (self.root / paths[-1]).write_text("demo==1.0\n")
        (self.root / paths[0]).write_text("unlisted==2.0\n")
        self.warning_until_release("unregistered")

    def test_pyproject_tool_config(self):
        path = self.root / "pyproject.toml"
        path.write_text("[tool.ruff]\nline-length = 100\n[tool.black]\nline-length = 100\n")
        with redirect_stdout(io.StringIO()):
            self.assertEqual(gate.check(self.root, release=True), 1)
        for config in ('[project]\ndependencies = ["demo"]', '[build-system]\nrequires = ["wheel"]',
                       '[tool.poetry.dependencies]\nexample = "*"', '[tool.ruff',
                       '[project]\ndynamic = ["dependencies"]',
                       '[dependency-groups]\ntest = ["pytest>=8"]'):
            path.write_text(config)
            with self.subTest(config=config):
                self.warning_until_release("pyproject.toml")

    def test_multiline_action_fails_explicitly(self):
        for marker in (">-", "|", "|+"):
            with self.subTest(marker=marker), self.assertRaisesRegex(ValueError, "standalone"):
                list(gate.actions("build.yml", f"- uses: {marker}\n    example/demo@v7\n"))

        with self.assertRaisesRegex(ValueError, "standalone"):
            list(gate.actions("build.yml", "- uses: example/demo@v7\n    more\n"))
        action = "- uses: example/demo@v7\n  with:\n    path: source"
        self.assertEqual(len(list(gate.actions("build.yml", action))), 1)

    def test_license_identifiers_and_expressions(self):
        for value in ("Unlicense", "LicenseRef-Vendor", "(MIT OR Apache-2.0) AND BSD-2-Clause",
                      "Apache-2.0 WITH LLVM-exception"):
            self.save(["ship", *self.row[1:3], value, self.row[4], self.notice])
            with self.subTest(value=value):
                self.assertEqual(gate.check(self.root), 1)

    @staticmethod
    def git(path, *args):
        return subprocess.check_output(
            ["git", "-c", "user.name=test", "-c", "user.email=test@example.org", *args],
            cwd=path).decode().strip()

    def init_fixture(self, path):
        # A fixture commit also serves as a 40-character GitHub Actions revision.
        self.git(path, "init", "-q", "--object-format=sha1")

    def module(self, name, url, *, parent=None, reuse=None):
        parent = parent or self.root
        child = parent / name
        if reuse:
            self.git(parent, "clone", "-q", str(reuse), name)
        else:
            child.mkdir(parents=True, exist_ok=True)
            if not (child / ".git").exists():
                self.init_fixture(child)
            self.git(child, "commit", "--allow-empty", "--no-gpg-sign", "-qm", "fixture")
        rev = self.git(child, "rev-parse", "HEAD")
        with (parent / ".gitmodules").open("a", encoding="utf-8") as stream:
            stream.write(f'[submodule "{name}"]\npath = {name}\nurl = {url}\n')
        self.git(parent, "add", ".gitmodules")
        self.git(parent, "update-index", "--add", "--cacheinfo", f"160000,{rev},{name}")
        return rev

    def test_only_github_repository_roots_are_normalized(self):
        root = "https://github.com/example/lib"
        self.assertEqual(gate.source_key("https://github.com/Example/Lib.git/"), root)
        for url in (root + "/action.git", "https://github.com:443/Example/Lib/action.git",
                    "https://example.org/lib.git"):
            self.assertEqual(gate.source_key(url), url)

    def test_github_repository_ports(self):
        root = "https://github.com/example/lib"
        self.assertEqual(gate.source_key("https://GitHub.com:443/Example/Lib.git/"), root)
        self.assertEqual(gate.source_key("https://github.com:8443/Example/Lib.git"),
                         "https://github.com:8443/example/lib")

    def test_one_notice_covers_ci_and_firmware(self):
        url = "https://github.com/example/lib"
        rev = self.module("bsw/lib", url + ".git")
        workflow = self.root / ".github/workflows/build.yml"
        workflow.parent.mkdir(parents=True)
        workflow.write_text(f"- uses: example/lib@{rev}\n")
        for source in (url, url + ".git", "https://github.com:443/Example/Lib.git"):
            row = ["runtime", source, rev, "MIT", self.row[4], self.notice]
            self.save(self.row, row)
            with redirect_stdout(io.StringIO()) as stream:
                self.assertEqual(gate.check(self.root, release=True), 2)
            rows = csv.DictReader(io.StringIO(stream.getvalue()))
            self.assertEqual({r["source"] for r in rows if r["scope"] == "runtime"},
                             {url, url + ".git"})
        self.save(self.row, row, ["ci", url, rev, *self.row[3:]])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            gate.check(self.root)
        self.save(self.row, ["ci", url, rev, *self.row[3:]])
        with self.assertRaisesRegex(ValueError, "review use"):
            gate.check(self.root)

    def test_shared_test_and_tool(self):
        url = "https://example.org/lib.git"
        rev = self.module("tests/lib", url)
        self.module("tools/lib", url, reuse=self.root / "tests/lib")
        for scope in ("test", "tool", "build"):
            self.save(self.row, [scope, url, rev, *self.row[3:]])
            with redirect_stdout(io.StringIO()) as stream:
                self.assertEqual(gate.check(self.root, release=True), 2)
            self.assertIn("tests/lib", stream.getvalue())
            self.assertIn("tools/lib", stream.getvalue())
        self.module("bsw/lib", url, reuse=self.root / "tests/lib")
        with self.assertRaisesRegex(ValueError, "review use"):
            gate.check(self.root)

    def test_new_input_channels(self):
        for name, value in (("package.json", "{}"), ("vendor/copy.c", ""),
                            ("CMakeLists.txt", "FetchContent_Declare(lib URL url)")):
            path = self.root / name
            path.parent.mkdir(exist_ok=True)
            path.write_text(value)
            self.warning_until_release("Review")
            path.unlink()

    def test_recursive_gitlinks(self):
        suite = self.root / "tests/suite"
        suite.mkdir(parents=True)
        self.init_fixture(suite)
        url = "https://example.org/suite"
        nested = self.module("nested", url + "/nested", parent=suite)
        outer = self.module("tests/suite", url)
        row = ["test", url, outer, *self.row[3:]]
        self.save(self.row, row, ["test", url + "/nested", nested, *self.row[3:]])
        self.assertEqual(gate.check(self.root), 3)
        self.save(self.row, row)
        self.warning_until_release("nested")


if __name__ == "__main__":
    unittest.main()
