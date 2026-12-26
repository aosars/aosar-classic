# Contributing to AOSAR Classic

English | [简体中文](CONTRIBUTING.zh-CN.md)

Follow the [AOSAR contribution policy](https://github.com/aosars/aosar/blob/main/CONTRIBUTING.md)
for commits, reviews and bilingual updates. Chinese commit descriptions and
discussion are welcome.

## Third-party dependencies

For dependency changes, follow the [shared policy](https://github.com/aosars/aosar/blob/main/dependencies/README.md)
and update the [local register][register]. Check release declarations with
`python tools/check_dependencies.py --release`.

Leave `review` blank for development. For `runtime`, `ship` or `commercial`,
replace internal IDs with public HTTPS notice links. Site roots and explicit
ports are supported. Use ASCII hostnames. Paths may contain non-ASCII
characters. Confirm the notice is public and applies to the version.
For GitHub repository roots, the checker treats `:443` as the default.
Other ports and Action subpaths stay distinct.
After syncing the checker and tests, run `python -B tools/test_dependencies.py`.

Ruff is optional. The root `pyproject.toml` sets a 100-character line length
for Python formatting.

`tests/vendor/cmock` pins CMock v2.7.0. Run
`git submodule update --init --recursive` to fetch its `vendor/unity` and
`vendor/c_exception` submodules too. Host tests currently build only Unity
v2.7.0 from this tree. CMock is available for future mock generation.
Current tests do not require the generator.

When updating CMock, check both nested commits and update changed entries in
the register. Preserve the MIT terms and attribution for each component shipped
in test packages.

## Before submitting

- Follow the [C coding standard](docs/c-coding-standard.md) and
  [comment standard](docs/c-comment-standard.md). Limit project-owned
  `CMakeLists.txt`, `*.cmake` and preset JSON files to 80 characters per line.
- Run the [host quick start](README.md#getting-started), then
  `cmake --workflow --preset host-debug-det` to check
  development error detection.
- Describe affected interfaces, configuration, errors and results in the PR.
  Update both languages and distinguish host evidence from board results.

The [coverage workflow](.github/workflows/coverage.yml) reports line, branch and
function coverage for `bsw/`. Download `bsw-coverage` and open `index.html` or
import `bsw.info` into an LCOV viewer.

## Documentation site

In a Python 3.11 virtual environment, run
`python -m pip install -r docs/site/requirements.txt`, then
`python docs/site/build.py`. Pass `.build/Linux/host-coverage/report` as
an argument to include coverage. Serve `.build/site/` at `/aosar-classic/`.
Add both editions of new pages and register them in `docs/site/mkdocs.yml`.

The site ships [notices](docs/third-party.md) and editable search sources.
Record the site distribution review in both notice pages and
`docs/site/third-party.json`. On changes, compare the upstream lock, embedded
code (including clipboard), maps, icons, license texts, search sources and
LLVM stylesheet before updating digests. The build checks each language
script against its components and source. Before pruning, it checks HTML
links, image candidates (`srcset` and `imagesrcset`), inline styles and
stylesheets for references to the files being removed. Check any assets
loaded dynamically when upgrading the theme. Keep the entire `.build/site/`,
including the matching offline inventory at `docs/site/third-party.json`.
Check that source code shown in optional coverage reports can be published.

Verify the payload from the root after building. The worker test runs English,
Chinese and mixed queries with Node.js 20+.

```sh
python docs/site/check_assets.py
python -B docs/site/test_assets.py
node docs/site/test_search.mjs
```

[Pages](.github/workflows/pages.yml) checks documentation on pull requests.
For a public repository, select GitHub Actions in Settings → Pages, then
run Coverage on `main`. Pages publishes only the current `main` revision
with its matching report.

## Release workflow

Follow the [shared release procedure](https://github.com/aosars/aosar/blob/main/CONTRIBUTING.md#release-workflow)
for the [English](CHANGELOG.md) and [Chinese](CHANGELOG.zh-CN.md) changelogs.
The [release workflow](.github/workflows/release.yml) also tests
Release builds on Windows and Linux and publishes both entries in full.
On Linux, Debug runs `cantp_cross_config` and `cantp_cross_sparse`
in separate directories. The Release step skips both after Debug
succeeds. Running `cmake --workflow --preset host-release` on its own
still includes both Linux cross builds.

## Contribution licensing

Submit only material you may contribute under the [applicable terms](LICENSE).
Keep Apache-2.0 contributions under Apache-2.0. For patches to dual-licensed
files, identify the source and permissions you can grant. Before merging into
the dual-licensed version, maintainers must verify both MPL distribution and
proprietary sublicensing rights. An MPL-only submission gives no automatic
commercial sublicense and must stay out of that version until separately
authorized. Review new files individually and include SPDX identifiers.

No blanket CLA is required. Keep signed forms and ownership evidence private.
Keep vendor SDKs, MCAL and proprietary sources outside the repository.
Third-party software and AUTOSAR specifications retain their own terms.

[register]: https://github.com/aosars/aosar-classic/blob/main/dependencies/registry.csv
