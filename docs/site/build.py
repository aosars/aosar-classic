# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

"""Generate the bilingual documentation and optional LLVM coverage report."""

import csv
import json
import logging
import re
import shutil
import subprocess
import sys
from collections import Counter
from itertools import groupby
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


def module_rows():
    """Check the R26-11 inventory and project links before publishing either translation."""
    with (ROOT / "docs/classic-modules.csv").open(encoding="utf-8-sig", newline="") as source:
        rows = list(csv.DictReader(source))
    counts = Counter(row["Kind"] for row in rows)
    if counts != {"Module": 101, "Library": 10, "File": 4, "Extension": 1}:
        raise ValueError(f"Unexpected Classic inventory: {counts}")
    names = {row["Module"] for row in rows}
    if len(names) != len(rows) or len({row["Id"] for row in rows}) != len(rows):
        raise ValueError("Duplicate Classic module or ID")
    prefix = "https://www.autosar.org/fileadmin/standards/R26-11/CP/AUTOSAR_CP_"
    specs = {}
    for row in rows:
        name = row["Module"]
        if None in row or any(not cell or not cell.strip() or "|" in cell for cell in row.values()):
            raise ValueError(f"{name}: invalid matrix row")
        if not re.fullmatch(r"P[1-9]", row["Priority"]):
            raise ValueError(f"{name}: invalid development priority")
        ref = row["Reference"]
        if row["Kind"] == "Extension":
            if row["Id"] != "-" or not (ROOT / ref).is_file():
                raise ValueError(f"{name}: check extension ID and contract")
        elif name == "Cdd":
            guide = prefix + "EXP_CDDDesignAndIntegrationGuideline.pdf"
            if row["Id"] != "255/2048-4095" or ref != guide:
                raise ValueError("Check Cdd ID allocation and guide")
        else:
            if not re.fullmatch(r"[1-9][0-9]*", row["Id"]) or int(row["Id"]) >= 255:
                raise ValueError(f"{name}: invalid R26-11 ID")
            if not re.fullmatch(re.escape(prefix) + r"SWS_[A-Za-z0-9_]+\.pdf", ref):
                raise ValueError(f"{name}: expected an R26-11 CP specification")
            specs[name] = ref
        links = []
        for field in ("Uses", "Optional"):
            if row[field] != "-":
                links.extend(row[field].split())
        if len(set(links)) != len(links) or name in links or not names.issuperset(links):
            raise ValueError(f"{name}: invalid module references {links}")
        path = row["Evidence"]
        if (row["Status"] == "Open") != (path == "-") or (
            path != "-" and not (ROOT / path).is_file()
        ):
            raise ValueError(f"{name}: check status and evidence {path}")
    # SchM and Rte share one SWS. BSW General and Transformer General span rows.
    if len(set(specs.values())) != 113 or specs.get("SchM") != specs.get("Rte"):
        raise ValueError("Expected 113 distinct specifications, with only SchM and Rte sharing")
    return sorted(rows, key=lambda row: row["Priority"])


def module_tables(rows, lang, summary):
    """Use the same dependency edges and evidence for both languages."""
    # The repository pages must also give correct totals without a site build.
    counts = Counter(
        row[key] for row in rows if row["Kind"] == "Module" for key in ("Status", "Priority")
    )
    totals = re.findall(r"^\| (\w+)\b[^|\n]*\| ([0-9]+) \|", summary, re.M)
    if sorted((label, int(n)) for label, n in totals) != sorted(counts.items()):
        raise ValueError(f"{lang}: check module status and priority totals against {dict(counts)}")
    zh = lang == "ZH"
    states = {"Open": "待开发", "Stub": "接口桩", "Sim": "模拟", "Binding": "绑定", "Partial": "部分实现"}
    kinds = {"Extension": "扩展", "Library": "库", "File": "特殊文件"}
    heading = (
        "| 条目与状态 | 适用范围与依赖 | 主机 | MCU | 配置工具 |"
        if zh
        else "| Entry and status | Scope and dependencies | Host | MCU | Tooling |"
    )
    lines = []
    for priority, group in groupby(rows, key=lambda row: row["Priority"]):
        lines.extend(["", f"### {priority}", "", heading, "| --- | --- | --- | --- | --- |"])
        for row in group:
            ref = row["Reference"]
            if row["Kind"] == "Extension":
                ref = Path(ref).relative_to("docs").with_suffix(".zh-CN.md" if zh else ".md")
                ref = ref.as_posix()
            title = f"[{row['Module']}]({ref})"
            if row["Id"] != "-":
                title += f" · {row['Id']}"
            state = states[row["Status"]] if zh else row["Status"]
            if row["Evidence"] != "-":
                state = f"[{state}](../{row['Evidence']})"
            label = row["Layer"]
            if row["Kind"] != "Module":
                label = kinds[row["Kind"]] if zh else row["Kind"]
            scope = row["Scope" + lang]
            if row["Uses"] != "-":
                scope += "<br>→ " + row["Uses"]
            if row["Optional"] != "-":
                scope += "<br>+ " + row["Optional"]
            checks = [row[key + lang] for key in ("Host", "MCU", "Tool")]
            entry = f"{title}<br>{label} · {state}"
            lines.append("| " + " | ".join([entry, scope, *checks]) + " |")
    return "\n".join(lines) + "\n"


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

        modules = module_rows()
        for page in pages(config.nav):
            for suffix, locale in ((".md", ".md"), (".zh-CN.md", ".zh.md")):
                target = src / page.with_suffix(locale)
                target.parent.mkdir(parents=True, exist_ok=True)
                text = prepare(page.with_suffix(suffix), report_url)
                if page.name == "classic-modules.md":
                    text += module_tables(modules, "EN" if locale == ".md" else "ZH", text)
                target.write_text(text, encoding="utf-8")
        shutil.copytree(ROOT / "docs/assets", src / "docs/assets")
        for name in (
            "classic-modules.csv", "classic-modules.csv.license",
            "bsw-requirements.csv", "misra-baseline.csv",
        ):
            shutil.copy(ROOT / "docs" / name, src / "docs")
        shutil.copytree(HERE / "notices", src / "docs/site/notices")
        shutil.copy(HERE / "third-party.json", src / "docs/site")
        build(config)
        if report:
            coverage(report, Path(config.site_dir))
        subprocess.run([sys.executable, str(HERE / "check_assets.py"), "--finish-build"], check=True)


if __name__ == "__main__":
    main()
