# Sass framework benchmark

This is a synthetic, single-invocation compilation workload for comparing Sass
compilers. `frameworks.scss` combines the pinned Sass sources of GOV.UK
Frontend, Bulma, Carbon, Foundation for Sites, Bootstrap, USWDS, UIkit,
Vuetify, and Material Components Web. It invokes Foundation's
`foundation-everything` mixin; UIkit uses its required variables and mixins.
For Vuetify it includes the core styles and the VApp, VBtn, VCard and
VTextField component styles, not every component. Material here means
[Material Components Web](https://github.com/material-components/material-components-web),
which is no longer actively maintained. The frameworks' styles can conflict;
this is not a stylesheet intended for a website.

## Run

Use Node.js 20.19 or newer, npm, and an independently built SassC executable
from this LibSass fork. From this directory:

```text
npm ci --ignore-scripts
npm test
npm run bench -- --compiler dart --warmup 1 --runs 3
npm run bench -- --compiler sassc --sassc ..\sassc\bin\sassc.exe --warmup 1 --runs 3
```

Replace the SassC path with the executable to test. Paths to `--sassc` are
resolved relative to the invocation's working directory. Dart Sass uses the
pinned npm package. `node run.js --help` lists the options. Use `--json` for
machine-readable results. No compiler is built automatically; record its
revision, build configuration, operating system and hardware with results.

Each iteration starts a new compiler process with expanded output and source
maps disabled. Compiler warnings are disabled (`--quiet`) for both compilers;
errors remain fatal and are printed. Wall time includes process startup,
reading dependencies and capturing CSS on stdout, but excludes hashing and
marker checks. Run compilers sequentially on an otherwise idle machine;
repeat measurements to account for caching and system noise. The median,
individual timings, byte count and SHA-256 are reported. The runner checks
for representative selectors from all nine frameworks and rejects inconsistent
output between iterations. These checks are not a semantic correctness test.
Different compilers can produce different CSS and hashes; do not treat the
hashes as proof of equivalent output. In particular this benchmark is not the
Sass specification test suite. CSS is not written to the repository.

## Third-party licenses

Only the benchmark's own files are included here; `node_modules` is not
vendored. Pinning dependencies does not relicense them under LibSass's MIT
license. Based on the pinned packages and upstream license texts:

| Package | Version | License |
| --- | --- | --- |
| GOV.UK Frontend | 6.6.0 | MIT ([upstream license](https://github.com/alphagov/govuk-frontend/blob/v6.6.0/LICENSE.txt)) |
| Bulma | 1.0.4 | MIT |
| Carbon `@carbon/styles` | 1.121.0 | Apache-2.0 |
| Foundation for Sites | 6.9.0 | MIT |
| Bootstrap | 5.3.9 | MIT |
| USWDS | 3.14.0 | Mixed: primarily public domain/CC0, with Apache-2.0, SIL OFL, MIT and other separately licensed materials; see its `LICENSE.md` |
| UIkit | 3.25.31 | MIT |
| Vuetify | 4.3.6 | MIT |
| Material Components Web | 14.0.0 | MIT |
| Dart Sass (`sass`) | 1.108.2 | MIT |

These permissive licenses can coexist with an MIT-licensed project, but their
own conditions still apply. In particular, Apache-2.0 material remains under
Apache-2.0, and applicable copyright notices, license texts and NOTICE files
must be preserved. USWDS includes separately licensed assets; consult its
full license before distributing them. The GOV.UK npm package does not include
its root license file: obtain the linked upstream license if redistributing
it. Transitive dependencies have their own terms. Anyone redistributing
packages, assets, or generated CSS must review and retain all applicable
third-party license and notice information; `--quiet` and generated CSS are
not substitutes for those notices. This summary is not legal advice.
