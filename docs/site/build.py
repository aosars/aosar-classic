# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

"""Generate the bilingual documentation and optional LLVM coverage report."""

import json
import logging
import re
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from urllib.parse import unquote, urljoin, urlsplit

from markdown.extensions import Extension
from markdown.treeprocessors import Treeprocessor
from mkdocs.commands.build import build
from mkdocs.config import load_config

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


class RepositoryLinks(Treeprocessor):
    """Resolve real links before MkDocs checks page paths and anchors."""

    def run(self, root):
        context = self.md.treeprocessors["relpath"]
        page = Path(context.file.src_uri)
        for link in root.iter("a"):
            href = link.get("href", "")
            url = urlsplit(href)
            if url.scheme or url.netloc or not url.path or url.path.startswith("/"):
                continue
            if (url.path.startswith("site/notices/") or url.path == "site/third-party.json"
                    or url.path.endswith((".csv", ".svg"))):
                continue
            same_language = url.path.endswith(".zh-CN.md") == page.name.endswith(".zh.md")
            if url.path.endswith(".md") and same_language:
                link.set("href", href.replace(".zh-CN.md", ".md"))
                continue

            target = (ROOT / page.parent / unquote(url.path)).resolve()
            if not target.is_relative_to(ROOT) or not target.exists():
                raise FileNotFoundError(f"{page}: missing repository link {href}")
            kind = "tree" if target.is_dir() else "blob"
            base = f"{context.config.repo_url}/{kind}/main/{page.as_posix()}"
            link.set("href", urljoin(base, href))


class SiteMarkdown(Extension):
    def extendMarkdown(self, md):
        md.treeprocessors.register(RepositoryLinks(md), "repository_links", 1)


def prepare(path, report_url):
    """Replace only the repository header. Material provides a language picker."""
    text = (ROOT / path).read_text(encoding="utf-8")
    if path.parent == Path(".") and path.stem.startswith("README"):
        title = "# ![AOSAR Classic](docs/assets/aosar-classic-color.svg)"
        if report_url:
            label = "BSW 行覆盖率" if path.stem.endswith(".zh-CN") else "BSW line coverage"
            title += f"\n\n[![{label}]({report_url}.svg)]({report_url}/)"
        return re.sub(
            r"\A<h1 .*?\n(?:\[English\]|English \|)[^\n]+", title, text, flags=re.S
        )
    return re.sub(
        r"\A(#[^\n]+\n\n)(?:English \| )?\[(?:English|简体中文)\]"
        r"\([^)]*\)(?: \| 简体中文)?(?: \| *)?", r"\1", text,
    )


def coverage(report, site):
    summary = json.loads((report / "summary.json").read_text(encoding="utf-8"))
    lines = summary["data"][0]["totals"]["lines"]
    percent = lines["covered"] * 100 / lines["count"]
    badge = (HERE / "coverage.svg.in").read_text(encoding="utf-8")
    (site / "coverage.svg").write_text(
        badge.replace("@percent@", f"{percent:.2f}%"), encoding="utf-8"
    )
    # Keep LLVM's relative links intact. LCOV and JSON stay in the CI artifact.
    dest = site / "coverage"
    shutil.copytree(report / "coverage", dest / "coverage")
    for name in ("index.html", "style.css"):
        shutil.copy(report / name, dest)


def pages(nav):
    """Publish only the Markdown pages listed in the bilingual navigation."""
    for item in nav:
        for value in item.values() if isinstance(item, dict) else [item]:
            if isinstance(value, list):
                yield from pages(value)
            elif value.endswith(".md"):
                yield Path(value)


def main():
    logging.basicConfig(level=logging.INFO)
    report = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    with TemporaryDirectory() as tmp:
        config = load_config(config_file=str(HERE / "mkdocs.yml"), docs_dir=tmp)
        src = Path(tmp)
        config.markdown_extensions.append(SiteMarkdown())
        report_url = urlsplit(config.site_url).path + "coverage" if report else None
        if report:
            config.nav.append({"Coverage report": report_url + "/"})

        for page in pages(config.nav):
            for suffix, locale in ((".md", ".md"), (".zh-CN.md", ".zh.md")):
                target = src / page.with_suffix(locale)
                target.parent.mkdir(parents=True, exist_ok=True)
                text = prepare(page.with_suffix(suffix), report_url)
                target.write_text(text, encoding="utf-8")
        shutil.copytree(ROOT / "docs/assets", src / "docs/assets")
        for name in ("bsw-requirements.csv", "misra-baseline.csv"):
            shutil.copy(ROOT / "docs" / name, src / "docs")
        shutil.copytree(HERE / "notices", src / "docs/site/notices")
        shutil.copy(HERE / "third-party.json", src / "docs/site")
        build(config)
        if report:
            coverage(report, Path(config.site_dir))
        subprocess.run([sys.executable, str(HERE / "check_assets.py"), "--finish-build"], check=True)


if __name__ == "__main__":
    main()
