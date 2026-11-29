# needful-enhanced docs

This directory is the source for [needful.metaeducation.com](https://needful.metaeducation.com),
built with Jekyll and the [just-the-docs](https://just-the-docs.com) theme.

## Look and feel

The site uses a custom just-the-docs color scheme named `needful`: deep green
with saffron and gold accents, matching the banner art in `assets/images/`.
Everything theme-related lives in these files:

| File | Role |
|---|---|
| `_config.yml` | Selects `color_scheme: needful`, favicon, callouts, copy button |
| `_sass/color_schemes/needful.scss` | Maps the palette onto the theme's named color slots |
| `_sass/custom/setup.scss` | The palette (`$needful-*`) and font families (Playfair Display, Source Sans 3, JetBrains Mono) |
| `_sass/custom/custom.scss` | Ornaments: heading rules, star dividers, sidebar mandala, syntax colors, homepage hero |
| `_includes/head_custom.html` | Google Fonts link, icons, social preview image |
| `_includes/title.html` | Sidebar wordmark with the mandala mark |
| `_includes/nav_footer_custom.html` | Sidebar footer ("Do the needful.") |
| `_includes/footer_custom.html` | Page footer colophon |
| `assets/images/needful-banner.jpg` | Hero image on the homepage |
| `assets/images/needful-mark.png`, `favicon.ico` | Mandala crop from the banner |

Callouts are configured as `note`, `tip`, `warning`, and `important`:

```markdown
{: .warning }
> Text of the callout.
```

## Page inventory

Listed in sidebar order, which is set by `nav_order` in each page's YAML
front matter.

| File | URL | Topic |
|---|---|---|
| `index.md` | `/` | Homepage, feature table, getting started |
| `need.md` | `/need` | `Need(T)` -- non-null/non-zero type |
| `option.md` | `/option` | `Option(T)` -- Rust-like optional |
| `fallible.md` | `/fallible` | `Fallible(T)` -- must-use Option(T), and the `*_none` discharge vocabulary |
| `status.md` | `/status` | `Status(T)` -- zero-means-okay return codes: must-use, no truth value, and the `*_okay` vocabulary |
| `result.md` | `/result` | `Result(T)` -- cooperative error propagation |
| `cast.md` | `/cast` | Cast family: `cast`, `m_cast`, `raw_cast`, etc. |
| `nocast.md` | `/nocast` | `nocast`, `needful_nocast_0` -- C/C++ portability bridges |
| `comments.md` | `/comments` | `possibly`, `dont`, `heeded`, `unnecessary`, `definitely`, `impossible` |
| `contra.md` | `/contra` | `Contra(T)` / `Sink(T)` / `Init(T)` -- contravariant output parameters |
| `known.md` | `/known` | `known(T, expr)` -- compile-time type assertion inside macros |
| `unreachable.md` | `/unreachable` | `unreachable`, `dead_end` -- divergence hints |
| `precedence.md` | `/precedence` | How the prefix keywords parse, and when they need parentheses |
| `faq.md` | `/faq` | Frequently asked questions and design rationale |
| `design.md` | `/design` | **Read this before editing `needful.h`** -- the three-build-mode invariant, what belongs in the header, and what looks like a bug but isn't |
| `setup.md` | `/setup` | Installing needful-enhanced, enabling `NEEDFUL_CPP_ENHANCED`, full switch inventory |
| `c-as-cpp.md` | `/c-as-cpp` | Building C as C++ -- which C constructs a C++ compiler rejects, and the workaround for each |
| `threading.md` | `/threading` | Threading model for `Result(T)` hooks and corruption behavior |

## Embedded compile-time tests

Every code example in these pages that demonstrates a type-checked behavior
is also a live compile-time test.  Tag a fenced block with an HTML comment on
the immediately preceding line:

````markdown
<!-- doctest: positive-test -->
```cpp
// Full .cpp source -- compiled and run; must exit 0
```

<!-- doctest: negative-test -->
```cpp
// MATCH-ERROR-TEXT: no viable conversion   <- Clang
// MATCH-ERROR-TEXT: cannot convert         <- GCC / MSVC
// Full .cpp source -- must FAIL to compile
```
````

The `match=` shorthand injects `MATCH-ERROR-TEXT` comments automatically:

````markdown
<!-- doctest: negative-test match="no viable conversion|cannot convert" -->
```cpp
...
```
````

The HTML comment is **invisible in rendered output** -- Jekyll ignores it.
Only `tools/extract-doctests.py` reads it to extract the block into
`doctest-extracted/{positive,negative}/` inside the CMake build directory.
CMake runs the extractor at configure time; see `tests/README.md` for the
full workflow.

## Building the site locally

```sh
gem install bundler
cd docs
bundle init
bundle add jekyll just-the-docs
bundle exec jekyll serve
```

Then open `http://localhost:4000`.

The `remote_theme` in `_config.yml` is what GitHub Pages uses.  Local builds
may need `bundle add webrick` on Ruby 3+.
