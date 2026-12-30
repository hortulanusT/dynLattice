.PHONY: docs docs-clean docs-clean-only

# Clean all including documentation
clean-all: docs-clean-only

# doc-only assets: generated for the usage page, not needed for `tests`
doc_assets = tests/transient/test1_schematic.png tests/transient/test1_animate.gif
doc_assets += tests/transient/test4_schematic.png tests/transient/test4_animate.gif

# Generate documentation
docs: tests $(doc_assets)
	@doxygen doc/doxygen.conf

# Clean and regenerate documentation
docs-clean: tests $(doc_assets) docs-clean-only
	@doxygen doc/doxygen.conf

# Clean documentation only
docs-clean-only:
	@rm -rf doc/html

# Documentation assets
tests/transient/test1_schematic.png: tests/transient/test1_schematic.py tests
	@$<

tests/transient/test1_animate.gif: tests/transient/test1_animate.py tests tests/transient/test1/visual/step.pvd
	@$<

# the graphics need the ParaView frames of the transient tests 1 and 4, which `tests` only writes with PARAVIEW=1:
# after the tests, run them again with frames, so that their outputs and checks stay together
tests/transient/test1/visual/step.pvd tests/transient/test4/visual/step.pvd: tests/transient/test%/visual/step.pvd: tests
	@$(MAKE) -s PARAVIEW=1 -W tests/transient/test$*.pro tests/transient/test$*/result.pdf

tests/transient/test4_schematic.png: tests/transient/test4_schematic.py tests tests/transient/test4/visual/step.pvd
	@$<

tests/transient/test4_animate.gif: tests/transient/test4_animate.py tests tests/transient/test4/visual/step.pvd
	@$<
