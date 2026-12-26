\page benchmark Benchmarks


This page provides comprehensive documentation for the benchmark cases in the dynLattice project. These tests compare the implementation with the results from literature or ensure the correctness of the implementation in other ways.
For a deeper explanation please refer to the cited publications.

# Test Categories

The test suite is organized into scientific categories, each targeting specific physical phenomena:

- \subpage beambenchmarks - Static, elastic beam benchmarks  
- \subpage transientbenchmarks - Dynamic beam benchmarks
- \subpage plasticbenchmarks - Inelastic material benchmarks
- \subpage contactbenchmarks - Contact benchmarks
- \subpage integratorbenchmarks - Explicit integrators against exact and published results

# Test Execution

Execute tests using the Makefile system:

```bash
make tests              # Run all tests
make check              # Clean build and the short tests
make beam-tests         # Static beam networks
make transient-tests    # Dynamic simulations
make plastic-tests      # Inelastic materials  
make contact-tests      # Contact mechanics
make integrator-tests   # Explicit integrators
```

RUN THROUGH in a test result marks a known deviation that is reported, not judged.

# Test Structure

Each test category follows a consistent structure:
- **Configuration files** (`.pro`) - Test parameters and solver settings
- **Geometry files** (`.geo`) - GMSH mesh definitions
- **Processing scripts** (`.py`) - Post-processing and validation
- **Reference data** - Analytical or benchmark solutions for comparison
