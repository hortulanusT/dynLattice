# Contributing to dynLattice

Thank you for your interest in contributing to dynLattice! This guide will help you get started with development.

## Development Setup

1. **Fork and clone** the repository from GitHub
  - set up LFS to download the `.sif` file with the repository (without LFS you only get a small text file in its place)
  - otherwise simply download the `.sif` file directly from the [original repository](https://github.com/hortulanusT/dynLattice/blob/main/jive.sif)
  - alternatively build the `.sif` file yourself using the `.def` file and the additional dependencies listed in the [documentation](doc/install.md)
2. **Set up the container alias**
   ```bash
   alias jive="apptainer exec -e --env DISPLAY=$DISPLAY $(pwd)/jive.sif"
   ```
3. **Create a feature branch:**
   ```bash
   git checkout -b feature/your-feature-name
   ```
4. **Build and test:**
   ```bash
   jive make check
   ```

## Development Workflow

- Create feature branches
- Make atomic commits with clear messages
- Update documentation as needed
- Submit pull requests

Please also read the [rules for contributors and coding agents](AGENTS.md). They say how changes of results, reference data and tests are handled.

## Coding Standards

### Style Guidelines

- Use `#pragma once` for headers
- Follow existing naming conventions:
  - `PascalCase` for classes and types
  - `camelCase` for functions and variables
  - `camelCase_` for private/protected functions and variables
  - `UPPER_CASE` for constants and enum values (enums are unscoped)
- Argument lists put outputs before inputs
- Comments are short and plain, with about one literature reference per feature
- Python has 2-space indent
- C++ is formatted using `clang-format` (see also `.clang-format`)
- Document public interfaces with [Doxygen](https://doxygen.nl/) style comments
  - Use `///` (and `///<` for trailing member documentation)
  - Use `/** ... */` only for the `@file` header at the top of a file

### Documentation Example

```cpp
/// @brief Handle model actions for impact boundary conditions
/// @param action Action name to execute
/// @param params Action parameters
/// @param globdat Global data container
/// @return true if action was handled
virtual bool takeAction
    (const String &action,
     const Properties &params,
     const Properties &globdat) override;
```

## Adding New Components

### Materials (Rod Constitutive Models)

1. Create `src/materials/YourMaterial.h` and `src/materials/YourMaterial.cpp`
2. Inherit from the `Material` base class (`src/materials/Material.h`)
3. Implement required virtual methods for stress-strain relationships
4. Register in `_declareMaterials.cpp`

### Models (Boundary Conditions, Constraints, etc.)

1. Create `src/models/YourModel.h` and `src/models/YourModel.cpp`
2. Inherit from `jive::model::Model`
3. Implement `takeAction()` for relevant solver actions
4. Register in `_declareModels.cpp`

### Modules (Time Integration, I/O, etc.)

1. Create `src/modules/YourModule.h` and `src/modules/YourModule.cpp`
2. Inherit from `jive::app::Module`
3. Implement required module interface methods
4. Register in `_declareModules.cpp`

### Validation Tests

1. Choose the group in `tests/` (`beam`, `transient`, `plastic`, `contact` or `integrator`)
2. Add the required files there:
   - `testN.geo` for the geometry (GMSH format)
   - `testN.pro` for the problem; it can include the `input.pro`, `model.pro` and `output.pro` of the group
   - `testN.py` for the check and the figures
   - reference data, if needed, in `ref_data/`
3. Add the number of your test to the list of the group in `tests/testing.mk`
4. Describe the test and its reference solution in the `...Benchmarks.md` file of the group

## Build Commands

### Development Builds

```bash
# Debug build with symbols
jive make debug

# Standard build  
jive make

# Optimized build
jive make opt

# Clean build artifacts
jive make clean
```

### Testing

```bash
# Quick check for every change, about a minute on 6 cores:
# clean build without warnings, then the short tests
jive make check

# Run all validation tests
jive make tests

# Run specific test category
jive make beam-tests
jive make contact-tests
jive make plastic-tests
jive make transient-tests
jive make integrator-tests

# Run a single test
jive make tests/beam/test1/result.pdf
```

## CI Checks

On every pull request targeting `main`, two checks run in CI:

**Numerical regression tests** — `make tests` runs the validation benchmarks. Each compares its output with an exact solution, a conserved quantity or the reference data in `tests/<...>/ref_data`.

**Hygienic build** — New code in `src/` __should__ compile without warnings with additional flags enabled:

| Flag | What it catches |
| ---- | --------------- |
| `-Wextra` | Additional warnings beyond `-Wall` |
| `-Wpedantic` | Deviations from ISO specifications |
| `-Wshadow` | Local variables that hide an outer-scope variable |
| `-Wsuggest-override` | Virtual overrides missing the `override` keyword |
| `-Wold-style-cast` | old, C-style casts (`(Type)expr`) |
| `-Woverloaded-virtual` | Derived-class functions that accidentally hide a base virtual |
| `-Wdouble-promotion` | Implicit `float` → `double` conversions |
| `-Wundef` | Macros used in `#if` that are not defined |
| `-Wnon-virtual-dtor` | Classes with virtual functions but a non-virtual destructor |
| `-Winit-self` | Variables initialised with themselves (`int x = x`) |
| `-Wconversion` | Implicit narrowing conversions |
| `-Wsign-conversion` | Implicit signed/unsigned conversions |
| `-Wfloat-equal` | Direct `==` / `!=` comparisons of floating-point values |

Locally, `jive make check` runs the hygienic build and the short tests, `jive make tests` all tests.

CI fails if any benchmark exits non-zero, or if any warning originates from project sources (`src/`). Third-party or library headers are not checked.

### Documentation

```bash
# Generate API documentation
jive make docs

# Open documentation in browser
firefox doc/html/index.html
```

### Debugging

```bash
# Debug with GDB
jive gdb bin/dynLattice-dbg

# Within GDB, print JEM/JIVE variables
(gdb) call dprint(&variable_name)
```

## Submitting Changes

1. Push your feature branch to your fork
2. Create a pull request
3. Provide a clear description of changes
4. Include relevant publications

## Getting Help

- **Issues**: Check [existing issues](https://github.com/hortulanusT/dynLattice/issues) first
- **Bugs**: Provide minimal test case and environment details
- **Questions**: Open a discussion or issue with your question
- **Documentation**: See `doc/` directory for technical details
