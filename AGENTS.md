# Rules for contributors and coding agents

These rules hold for every change, whether a person or a coding agent writes it. They add to the [contribution guide](CONTRIBUTING.md), which explains setup, style, build and tests. Read the [physics notes](doc/physics.md) before you change physics or numerics.

dynLattice is a small scientific community code, maintained by computational scientists rather than software engineers. Code that they can read beats elegant engineering.

## Changes

- Keep changes minimal and in the style of the surrounding code. New abstractions, templates, class hierarchies, dependencies, build tools or test frameworks need an agreement first.
- **The maintainer decides on everything that changes results:** formulation, mass treatment, time integrator, tolerances, material and contact laws, test inputs. Propose it in an issue, with options and expected consequences, before you write the code.
- Refactors and optimisations must not change results. Compare the output files of the affected tests before and after, and say whether they are identical or by how much they differ.
- **Never change reference data, tolerances or test scripts to make a test pass.** Report the discrepancy. New tests may bring their own reference data, with its source.
- `tests/` is for physics and numerics, not for edge cases of the code. Check those once and report the result.
- Do not change `jive.sif` or `jive.def`.

## Pull requests

- Read the whole diff before you open a pull request. Changes in `src/` written by an agent also need a second review, by another person or by a new agent session that has not written the code.
- Keep the text short and neutral, without measured values. Say whether results change, and check that every DOI is correct.

## Coding agents

- Commit, push or open a pull request only when asked. Add no attribution lines to commit messages: the pull request says whether an agent was used.
- Say what you ran, what you did not run and what failed.
- The alias `jive` of the guides does not exist in non-interactive shells. Write `apptainer exec jive.sif` instead, from the repository root.

## Build and tests

- `make` uses all cores; for fewer add e.g. `MAKEFLAGS=--jobs=6`.
- Header dependencies are not tracked: outside `make check`, run `make clean` after changing a header. After a failed build the old program is still in `bin/`.
- After changing an integrator run in `tests/testing.mk`, delete its CSV file: make does not notice the change.
- RUN THROUGH in a test result marks a known deviation that is reported, not judged.

## JEM/JIVE

- **Do not guess the API**, there is little public code. Search the headers in the container first:
  `apptainer exec jive.sif grep -rn "class MatmulChain" /home/user/jem/include /home/user/jive/include`
- Prefer JEM/JIVE facilities over `std::` or hand-written ones, also for small things (`jem::numeric::abs`, `sign`).
- `Vector a = b;` shares the data: `a *= 2.` also changes `b`.
- `MatmulChain`, `mul3` and `matmul` sum in different orders: identical results only for up to 3 columns.
- With `-p` on the command line a double needs a point (`32.`). `"...$(x)..."` in an input file rounds to 4 digits; `r = params.r;` is exact.

## Code

- Argument lists put outputs before inputs. Enums are unscoped, with upper-case values. Python has 2-space indent.
- Comments are short and plain, with about one literature reference per feature.
- Constraints that are applied again in every step use `jive_helpers::setDofValue` / `linkDofs`.
- Code that runs per element and step does not allocate memory: see the notes in `src/utils/helpers.h`.
