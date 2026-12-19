# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
"""Check the reviewed Material distribution and the files served to readers."""

import hashlib
from html.parser import HTMLParser
import json
import re
import sys
from pathlib import Path
from urllib.parse import unquote, urljoin, urlsplit

HERE = Path(__file__).resolve().parent
SITE = HERE.parents[1] / ".build/site"
NOTICES = Path("docs/site/notices")
INVENTORY = NOTICES.parent / "third-party.json"
LANGUAGES = {"en", "zh"}
# The input check runs before MkDocs is installed.
SITE_URL = next((line.partition(":")[2].split("#")[0].strip(" '\"")
                 for line in (HERE / "mkdocs.yml").read_text(encoding="utf-8").splitlines()
                 if line.startswith("site_url:")), "/")
SITE_PATH = urlsplit(SITE_URL).path.rstrip("/") + "/"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def compare(actual, expected, label):
    changed = sorted(key for key in set(actual) | set(expected)
                     if actual.get(key) != expected.get(key))
    require(not changed, f"{label}: review missing, added or changed files: {changed}")


def check_inputs(spec):
    notices = spec["notices"]
    compare({p.name: digest(p.read_bytes()) for p in (HERE / "notices").iterdir()
             if p.is_file()}, notices, "Notice sources")
    require(spec.get("review") == {"scope": "ship", "record": "docs/third-party.md"},
            "Missing site distribution review")
    components = spec["components"]
    used = {key for item in spec["assets"].values() for key in item["components"]}
    used.update(icon["component"] for icon in spec["icons"].values())
    used.update(components["clipboard"]["embedded"])
    require(spec["coverage"]["component"] == "llvm-cov", "Review coverage stylesheet")
    used.add(spec["coverage"]["component"])
    require(used == set(components), "Incomplete component inventory")

    pins = (HERE / "requirements.txt").read_text(encoding="utf-8").splitlines()
    require("mkdocs-material==" + components["material"]["version"] in pins,
            "Review Material version")
    for key, component in components.items():
        version = component["version"]
        source = component["source"]
        if key == "umd":
            require(version == f"(lunr-languages {components['lunr-languages']['version']})"
                    and source == components["lunr-languages"]["source"], "Review UMD version")
        else:
            require(re.fullmatch(r"\d+\.\d+\.\d+", version)
                    and source.startswith("https://") and version in source,
                    f"Review version and source for {key}")
        require(component["license"].upper() not in {"", "UNKNOWN", "NOASSERTION", "UNLICENSED"}
                and component["notice"] in notices, f"Incomplete record for {key}")
    for name, item in spec["assets"].items():
        require(item["components"], f"Missing components for {name}")
        if name.endswith(".map"):
            require(set(item["components"]) == set(spec["assets"][name[:-4]]["components"]),
                    f"Component mismatch for {name}")
        if name.startswith("assets/javascripts/lunr/min/") or "lunr-languages" in item["components"]:
            require(set(item["components"]) == {"lunr-languages", "umd"},
                    f"Review language components for {name}")
            source = Path(name).name.removesuffix(".min.js").replace(".", "-") + "-source.txt"
            require(item.get("source") == source and source in notices,
                    f"Missing corresponding source for {name}")
    for suffix in (".md", ".zh-CN.md"):
        page = (HERE.parent / ("third-party" + suffix)).read_text(encoding="utf-8")
        require("](site/third-party.json)" in page, f"Missing review link in {suffix}")
        for key, component in components.items():
            label = f"{component.get('name', key)} {component['version']}"
            entry = f"[{label}](site/notices/{component['notice']}) · `{component['license']}`"
            require(entry in page, f"Review {key} attribution in {suffix}")
        for name in notices:
            require(f"](site/notices/{name})" in page, f"Missing {name} link in {suffix}")


def css_links(text):
    return re.findall(r"""(?:url\(\s*|@import\s+)["']?([^"')\s;]+)""",
                      re.sub(r"/\*.*?\*/", "", text, flags=re.S), re.I)


class AssetLinks(HTMLParser):
    def __init__(self):
        super().__init__()
        self.links = set()
        self.in_style = False

    def handle_starttag(self, tag, attrs):
        self.in_style = tag == "style"
        for key, value in attrs:
            if not value:
                continue
            if key in {"href", "src", "poster"}:
                self.links.add(value)
            elif key in {"srcset", "imagesrcset"}:
                for candidate in value.split(","):
                    if candidate.strip():
                        self.links.add(candidate.split()[0])
            elif key == "style":
                self.links.update(css_links(value))

    def handle_data(self, data):
        if self.in_style:
            self.links.update(css_links(data))

    def handle_endtag(self, tag):
        if tag == "style":
            self.in_style = False


def check_references(page, text, unused):
    """Resolve local references against the same project path as MkDocs."""
    if page.endswith(".css"):
        links = css_links(text)
    else:
        parser = AssetLinks()
        parser.feed(text)
        parser.close()
        links = parser.links
    for link in links:
        url = urlsplit(urljoin(SITE_PATH + page, link))
        if url.scheme or url.netloc:
            continue
        target = unquote(url.path).removeprefix(SITE_PATH).lstrip("/")
        require(target not in unused, f"{page} still references {target}")


def check_site(site, spec, prune=False):
    # Check the exact output first. Remove only known, unchanged unused files.
    require(site.is_dir() and not site.is_symlink(), f"Invalid site: {site}")
    files = [p for p in site.rglob("*") if p.is_file()]
    assets = {p.relative_to(site).as_posix(): digest(p.read_bytes()) for p in files
              if p.is_relative_to(site / "assets") or
              (p.suffix.lower() in {".js", ".mjs", ".map", ".css", ".woff", ".woff2", ".ttf"}
               and p.relative_to(site).as_posix() != "docs/assets/site.css")}
    expected = {key: item["sha256"] for key, item in spec["assets"].items()}
    if (site / "coverage").exists():
        require((site / "coverage/index.html").is_file(), "Incomplete coverage report")
        expected["coverage/style.css"] = spec["coverage"]["sha256"]
    compare(assets, expected | spec["prune"] if prune else expected, "Theme assets")
    index = json.loads((site / "search/search_index.json").read_text(encoding="utf-8"))
    require(set(index["config"]["lang"]) == LANGUAGES, "Review search languages")
    inventory = site / INVENTORY
    require(inventory.is_file() and inventory.read_bytes() == (HERE / INVENTORY.name).read_bytes(),
            "Missing or changed offline inventory")
    published = {p.relative_to(site / NOTICES).as_posix(): digest(p.read_bytes())
                 for p in files if p.is_relative_to(site / NOTICES)}
    compare(published, spec["notices"], "Published licenses and sources")

    icons = set()
    for page in files:
        if page.suffix not in {".html", ".css"}:
            continue
        text = page.read_text(encoding="utf-8")
        check_references(page.relative_to(site).as_posix(), text, spec["prune"])
        if page.suffix == ".css" or page.is_relative_to(site / "coverage"):
            continue
        icons.update(digest(svg.encode()) for svg in re.findall(r"<svg\b.*?</svg>", text, re.S))
    require(icons == {entry["sha256"] for entry in spec["icons"].values()},
            "Inline SVG inventory changed")
    for lang in ("", "zh"):
        path = site / lang / "docs/third-party/index.html"
        html = path.read_text(encoding="utf-8")
        targets = {(path.parent / href).resolve() for href in re.findall(r'href="([^"]+)"', html)
                   if "/notices/" in href or href.endswith("/third-party.json")}
        require(inventory.resolve() in targets, f"Broken offline inventory link on {path}")
        for name in spec["notices"]:
            require((site / NOTICES / name).resolve() in targets,
                    f"Broken notice link on {path}: {name}")
    for name, item in spec["assets"].items():
        if name.endswith(".map"):
            mapping = json.loads((site / name).read_text(encoding="utf-8"))
            sources = mapping["sources"]
            modules = {key for src in sources for key in
                       re.findall(r"node_modules/((?:@[^/]+/)?[^/]+)", src)}
            require(modules == set(item["components"]) - {"material"},
                    f"Unreviewed source map inventory in {name}")
            if "clipboard" in modules:
                # clipboard is itself a bundle. Its nested code has no separate map rows.
                index = sources.index("node_modules/clipboard/dist/clipboard.js")
                code = mapping["sourcesContent"][index]
                nested = set(re.findall(r"node_modules/([^/]+)/", code))
                if "module.exports = delegate;" in code:
                    nested.add("delegate")
                require(nested == set(spec["components"]["clipboard"]["embedded"]),
                        "Review clipboard embedded components")
    if prune:
        for name in spec["prune"]:
            path = site / name
            require(path.resolve().is_relative_to((site / "assets").resolve()),
                    f"Unexpected theme path {path}")
            path.unlink()


def main():
    mode = sys.argv[1:]
    require(mode in ([], ["--inputs"], ["--finish-build"]), "Invalid check mode")
    spec = json.loads((HERE / "third-party.json").read_text(encoding="utf-8"))
    check_inputs(spec)
    if mode != ["--inputs"]:
        check_site(SITE, spec, prune=mode == ["--finish-build"])
    print(f"Checked {len(spec['components'])} site components and {len(spec['notices'])} notices/sources")


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, ValueError) as error:
        sys.exit(f"Site dependency review required: {error}")
