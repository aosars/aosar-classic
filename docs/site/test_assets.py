# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
"""Regression tests against an isolated copy of the generated Pages payload."""

from copy import deepcopy
import json
import shutil
import tempfile
import unittest
from pathlib import Path

from check_assets import (
    HERE, SITE, SITE_PATH, NOTICES, check_inputs, check_references, check_site, digest,
)


class PublishedFiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.site = Path(tmp.name) / "site"
        shutil.copytree(SITE, cls.site)
        cls.spec = json.loads((HERE / "third-party.json").read_text(encoding="utf-8"))
        check_inputs(cls.spec)
        check_site(cls.site, cls.spec)

    def reject(self, name, data, reason):
        path = self.site / name
        old = path.read_bytes() if path.exists() else None
        try:
            if data is None:
                path.unlink()
            else:
                path.write_bytes(data)
            with self.assertRaisesRegex(ValueError, reason):
                check_site(self.site, self.spec)
        finally:
            if old is None:
                path.unlink()
            else:
                path.write_bytes(old)

    def test_site_review_and_components(self):
        spec = deepcopy(self.spec)
        del spec["review"]
        with self.assertRaisesRegex(ValueError, "distribution review"):
            check_inputs(spec)
        spec = deepcopy(self.spec)
        next(iter(spec["assets"].values()))["components"] = []
        with self.assertRaisesRegex(ValueError, "Missing components"):
            check_inputs(spec)

    def test_license_version_and_notice_binding(self):
        for field, value in (("license", "UNKNOWN"), ("license", "MIT"),
                             ("version", "9.99.0"), ("notice", "tslib.txt")):
            spec = deepcopy(self.spec)
            spec["components"]["rxjs"][field] = value
            with self.subTest(field=field, value=value), self.assertRaisesRegex(ValueError, "rxjs"):
                check_inputs(spec)

    def test_embedded_code(self):
        spec = deepcopy(self.spec)
        spec["components"]["clipboard"]["embedded"].remove("tiny-emitter")
        del spec["components"]["tiny-emitter"]
        with self.assertRaisesRegex(ValueError, "clipboard embedded"):
            check_site(self.site, spec)
        self.reject(NOTICES / "tiny-emitter.txt", None, "Published licenses")

    def test_search_scripts_require_their_own_sources(self):
        name = "assets/javascripts/lunr/min/lunr.zh.min.js"
        for components in (["material"], ["lunr-languages", "umd"]):
            spec = deepcopy(self.spec)
            spec["assets"][name]["components"] = components
            del spec["assets"][name]["source"]
            with self.subTest(components=components), self.assertRaisesRegex(ValueError, "lunr.zh"):
                check_inputs(spec)

    def test_offline_inventory(self):
        self.reject("docs/site/third-party.json", b"{}", "inventory")
        self.reject("docs/site/third-party.json", None, "inventory")
        for lang in ("", "zh"):
            page = Path(lang) / "docs/third-party/index.html"
            html = (self.site / page).read_bytes()
            self.reject(page, html.replace(b"third-party.json", b"other.json"), "inventory")

    def test_html_and_css_references(self):
        path = "assets/images/favicon.png"
        target = "../../" + path
        for markup in (f"<img src={target}>",
                       f'<img srcset="other.png 1x, {target}?v=1 2x">',
                       f'<link imagesrcset="{target} 1x">',
                       f'<span style="background:url({target})"></span>',
                       f"<style>body {{ background:url('{target}') }}</style>",
                       f'<link href="{SITE_PATH}{path}">'):
            with self.subTest(markup=markup), self.assertRaisesRegex(ValueError, "favicon.png"):
                check_references("docs/third-party/index.html", markup, {path})
        for markup in (f'<img src="/docs/{path}">', f'<img src="https://example.org/{path}">',
                       f'<!-- <img src="/{path}"> -->', f'<script>const src="/{path}"</script>'):
            check_references("index.html", markup, {path})

    def test_referenced_asset_prevents_pruning(self):
        # Simulate the default favicon being used again, before removing any file.
        spec = deepcopy(self.spec)
        path = "assets/images/favicon.png"
        icon = self.site / path
        icon.parent.mkdir(exist_ok=True)
        icon.write_bytes(b"fixture")
        self.addCleanup(icon.unlink, missing_ok=True)
        spec["prune"] = {path: digest(icon.read_bytes())}
        page = self.site / "docs/third-party/index.html"
        original = page.read_bytes()
        self.addCleanup(page.write_bytes, original)
        page.write_bytes(original + b'<link rel="icon" href="../../assets/images/favicon.png?v=1">')
        with self.assertRaisesRegex(ValueError, "favicon.png"):
            check_site(self.site, spec, prune=True)
        self.assertTrue(icon.is_file())

    def test_coverage_style(self):
        if (self.site / "coverage").exists():
            self.reject("coverage/style.css", b"changed", "Theme assets")
            self.reject("coverage/style.css", None, "Theme assets")
            self.reject("coverage/index.html", None, "Incomplete coverage")
        else:
            with tempfile.TemporaryDirectory(dir=self.site) as folder:
                self.reject(Path(folder) / "style.css", b"unexpected", "Theme assets")

    def test_stylesheet_reference(self):
        css = "docs/assets/site.css"
        self.reject(css, b"body { background: url(../../assets/images/favicon.png) }", "favicon.png")

    def test_missing_license(self):
        self.reject(NOTICES / "Apache-2.0.txt", None, "Published licenses")

    def test_wrong_source(self):
        self.reject(NOTICES / "lunr-zh-source.txt", b"changed", "Published licenses")

    def test_extra_javascript(self):
        self.reject("extra.js", b"// new input", "Theme assets")

    def test_modified_bundle(self):
        script = next(k for k in self.spec["assets"] if k.endswith(".js"))
        self.reject(script, b"changed", "Theme assets")

    def test_search_scope(self):
        self.reject("search/search_index.json", b'{"config":{"lang":["en","fr"]}}',
                    "search languages")


if __name__ == "__main__":
    unittest.main()
