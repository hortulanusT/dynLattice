.PHONY: tests check beam-tests transient-tests integrator-tests clean-tests

tests: beam-tests transient-tests plastic-tests contact-tests integrator-tests

clean-all: clean-tests

# Every run first deletes its output of the run before, so that a test cannot pass on old files.

# SETTINGS
# the scripts write their figures to files: no display
export MPLBACKEND = Agg
# ParaView frames only on request, e.g. for a test that has run already:
#   make PARAVIEW=1 -W tests/contact/test2.pro tests/contact/test2/result.pdf
paraview = $(if $(PARAVIEW),,-p "Output.paraview.sampleWhen=false")
beam_cases = 1 2 4 5 6 7
transient_cases = 1 2 3 4
plastic_cases = 1 2a 2b 3 4 5 6 7
contact_cases = 1 2 3a 3b 3c 3d 3e 3f 4a 4b
integrator_cases = 1 2 3 4 5 6 7
# folders of the short tests, and of one integrator test with all four integrators (first: it has the longest runs)
check_tests = tests/integrator/test5 $(addprefix tests/beam/test, $(filter-out 4, $(beam_cases))) \
	$(addprefix tests/plastic/test, $(plastic_cases)) $(addprefix tests/contact/test, $(contact_cases)) tests/transient/test2

# QUICK CHECK for every change: clean build without warnings from src/, then the short tests
check:
	@$(RM_R) $(OBJDIR) $(program)
	@$(MAKE) HYGIENE=1 $(program) > bin/check.log 2>&1 || { tail -n 30 bin/check.log; exit 1; }
	@! grep "warning:" bin/check.log | grep "^src/"
	@$(MAKE) $(addsuffix /result.pdf, $(check_tests))

# general dependency of .pro files on .geo files
%.pro: %.geo

# BEAM TEST RESULTS
.PRECIOUS: tests/beam/test%/disp.csv tests/beam/test%/resp.csv

beam-tests: $(addprefix tests/beam/test, $(addsuffix /result.pdf, $(beam_cases)))

tests/beam/test0/result.pdf: tests/beam/test0.py\
															 tests/beam/test0/disp.csv\
															 tests/beam/test0/resp.csv\
															 tests/beam/test0_ref/disp.csv\
															 tests/beam/test0_ref/resp.csv
	@$<

tests/beam/test%/result.pdf: tests/beam/test%.py\
															 tests/beam/test%/disp.csv\
															 tests/beam/test%/resp.csv
	@$<

tests/beam/test%/disp.csv tests/beam/test%/resp.csv:\
															$(program) tests/beam/test%.pro
	@$(RM_R) $(dir $@)
	@$(MKDIR_P) $(dir $@)
	@$^ $(paraview) > tests/beam/test$*/run.log

tests/beam/test%.pro: tests/beam/input.pro tests/beam/output.pro tests/beam/model.pro

# TRANSIENT TEST RESULTS
.PRECIOUS: tests/transient/test%/disp.gz

transient-tests: $(addprefix tests/transient/test, $(addsuffix /result.pdf, $(transient_cases)))

tests/transient/test%/result.pdf: tests/transient/test%.py\
																	 tests/transient/test%/disp.gz
	@$<

tests/transient/test%/disp.gz: $(program) tests/transient/test%.pro
	@$(RM_R) $(dir $@)
	@$(MKDIR_P) $(dir $@)
	-@$^ $(paraview) > tests/transient/test$*/run.log

tests/transient/test%.pro: tests/transient/input.pro tests/transient/output.pro tests/transient/model.pro

# PLASTIC TEST RESULTS
.PRECIOUS: tests/plastic/test%/disp.csv tests/plastic/test%/resp.csv

plastic-tests: $(addprefix tests/plastic/test, $(addsuffix /result.pdf, $(plastic_cases)))

tests/plastic/test%/result.pdf: tests/plastic/test%.py\
															 tests/plastic/test%/disp.csv\
															 tests/plastic/test%/resp.csv
	@$<

tests/plastic/test%/disp.csv tests/plastic/test%/resp.csv:\
															$(program) tests/plastic/test%.pro
	@$(RM_R) $(dir $@)
	@$(MKDIR_P) $(dir $@)
	-@$^ $(paraview) > tests/plastic/test$*/run.log

tests/plastic/test%.pro: tests/plastic/input.pro tests/plastic/output.pro tests/plastic/model.pro

# CONTACT TEST RESULTS
.PRECIOUS: tests/contact/test%/disp.csv tests/contact/test%/resp.csv

contact-tests: $(addprefix tests/contact/test, $(addsuffix /result.pdf, $(contact_cases)))

tests/contact/test%/result.pdf: tests/contact/test%.py\
															 tests/contact/test%/disp.csv\
															 tests/contact/test%/resp.csv
	@$<

tests/contact/test%/disp.csv tests/contact/test%/resp.csv:\
															$(program) tests/contact/test%.pro
	@$(RM_R) $(dir $@)
	@$(MKDIR_P) $(dir $@)
	-@$^ $(paraview) > tests/contact/test$*/run.log

tests/contact/test%.pro: tests/contact/input.pro tests/contact/output.pro tests/contact/model.pro
tests/contact/test3b.pro: tests/contact/test3a.pro
tests/contact/test3c.pro: tests/contact/test3a.pro
tests/contact/test3d.pro: tests/contact/test3a.pro
tests/contact/test3e.pro: tests/contact/test3a.pro
tests/contact/test3f.pro: tests/contact/test3a.pro
tests/contact/test3c/result.pdf: tests/contact/test3a/disp.csv # 3c compares with 3a

# INTEGRATOR TEST RESULTS
# Each test runs its input several times, with other integrators, fixed time steps or settings; the scripts only
# evaluate the runs. $(call integrator_run,<test>,<run>,<integrator>,<time step>,<end time>,<further -p settings>,
# <|| true for a run that is meant to blow up>)
# writes tests/integrator/<test>/<run>.csv. Settings with a comma go into a variable first.
# With PARAVIEW=1 the runs that are made also write ParaView frames (every 1e-3) to <test>/<run>_visual/, e.g.
#   rm tests/integrator/test1/LeapFrog_3D_2.csv; make PARAVIEW=1 tests/integrator/test1/LeapFrog_3D_2.csv
# PARAVIEW_EVERY=<time> changes the interval of the frames.
integrator-tests: $(addprefix tests/integrator/test, $(addsuffix /result.pdf, $(integrator_cases)))

tests/integrator/test%/result.pdf: tests/integrator/test%.py
	@$<

integrator_inputs = tests/integrator/input.pro tests/integrator/model.pro tests/integrator/output.pro
leapfrog = -p "Solver.integrator.type='LeapFrog'"
milne = -p "Solver.integrator.type='MilneDevice'"
ode23 = -p "Solver.integrator.type='EmbeddedRK'" -p "Solver.integrator.kind='ode23'"
ode45 = -p "Solver.integrator.type='EmbeddedRK'" -p "Solver.integrator.kind='ode45'"
lumped = -p "Solver.integrator.mass='lumped'"
integrator_paraview = -p "Output.paraview.type='ParaView'" -p "Output.paraview.output_format='$$(@:.csv=_visual)/step%i'" \
	-p "Output.paraview.sampleWhen='t % $(or $(PARAVIEW_EVERY),1e-3) < deltaTime'" -p "Output.paraview.groups=['beams']" \
	-p "Output.paraview.beams.shape='Line2'" -p "Output.paraview.beams.disps=['dx','dy','dz']" \
	-p "Output.paraview.beams.otherDofs=['rx','ry','rz']" -p "Output.paraview.beams.node_data=['fint','fext']" \
	-p "Output.paraview.beams.el_data=['strain','stress']"

# a run that fails does not stop make: the script of the test then reports it
define integrator_run
tests/integrator/$(1)/result.pdf: tests/integrator/$(1)/$(2).csv
tests/integrator/$(1)/$(2).csv: $(program) tests/integrator/$(1).pro $(integrator_inputs)
	@$(RM_R) $$@ $$(@:.csv=_state.gz) $$(@:.csv=_visual)
	@$(MKDIR_P) $$(@D)
	-@$(program) tests/integrator/$(1).pro $(3) -p Solver.integrator.deltaTime=$(4) -p Solver.integrator.minDTime=$(4) \
		-p Solver.integrator.maxDTime=$(4) -p "control.runWhile='t < $(5) - $(4) / 2'" -p "Output.sampling.file='$$@'" \
		$(6) $(if $(PARAVIEW),$(integrator_paraview)) > $$(@:.csv=.log) $(7)
endef

# test 1, convergence order: four steps each, halving, to t = 1 (about one and a half periods of the first mode).
# MilneDevice only to 0.02, where its damping of the fast modes is small, at five steps. The steps start where the fastest mode
# (rotation and shear of the stubby elements, omega about 2e3) is resolved well enough for the asymptotic range. All schemes
# write every 1e-4 (the same times for every step: every N-th step, N in the call of every)
test1_planar = -p "model.model.init.veloVals=[1.,0.]" -p Solver.integrator.updateWhen=false
every = -p "Output.sampling.sampleWhen='i % $(1) < 1'"
$(eval $(call integrator_run,test1,LeapFrog_3D_0,$(leapfrog),2.5e-5,1.,$(call every,4)))
$(eval $(call integrator_run,test1,LeapFrog_3D_1,$(leapfrog),1.25e-5,1.,$(call every,8)))
$(eval $(call integrator_run,test1,LeapFrog_3D_2,$(leapfrog),6.25e-6,1.,$(call every,16)))
$(eval $(call integrator_run,test1,LeapFrog_3D_3,$(leapfrog),3.125e-6,1.,$(call every,32)))
$(eval $(call integrator_run,test1,LeapFrog_planar_0,$(leapfrog),2.5e-5,1.,$(test1_planar) $(call every,4)))
$(eval $(call integrator_run,test1,LeapFrog_planar_1,$(leapfrog),1.25e-5,1.,$(test1_planar) $(call every,8)))
$(eval $(call integrator_run,test1,LeapFrog_planar_2,$(leapfrog),6.25e-6,1.,$(test1_planar) $(call every,16)))
$(eval $(call integrator_run,test1,LeapFrog_planar_3,$(leapfrog),3.125e-6,1.,$(test1_planar) $(call every,32)))
$(eval $(call integrator_run,test1,Milne_3D_0,$(milne),4e-6,0.02,$(call every,25)))
$(eval $(call integrator_run,test1,Milne_3D_1,$(milne),2e-6,0.02,$(call every,50)))
$(eval $(call integrator_run,test1,Milne_3D_2,$(milne),1e-6,0.02,$(call every,100)))
$(eval $(call integrator_run,test1,Milne_3D_3,$(milne),5e-7,0.02,$(call every,200)))
$(eval $(call integrator_run,test1,Milne_3D_4,$(milne),2.5e-7,0.02,$(call every,400)))
$(eval $(call integrator_run,test1,Milne_planar_0,$(milne),4e-6,0.02,$(test1_planar) $(call every,25)))
$(eval $(call integrator_run,test1,Milne_planar_1,$(milne),2e-6,0.02,$(test1_planar) $(call every,50)))
$(eval $(call integrator_run,test1,Milne_planar_2,$(milne),1e-6,0.02,$(test1_planar) $(call every,100)))
$(eval $(call integrator_run,test1,Milne_planar_3,$(milne),5e-7,0.02,$(test1_planar) $(call every,200)))
$(eval $(call integrator_run,test1,Milne_planar_4,$(milne),2.5e-7,0.02,$(test1_planar) $(call every,400)))
$(eval $(call integrator_run,test1,ode23_3D_0,$(ode23),5e-5,1.,$(call every,2)))
$(eval $(call integrator_run,test1,ode23_3D_1,$(ode23),2.5e-5,1.,$(call every,4)))
$(eval $(call integrator_run,test1,ode23_3D_2,$(ode23),1.25e-5,1.,$(call every,8)))
$(eval $(call integrator_run,test1,ode23_3D_3,$(ode23),6.25e-6,1.,$(call every,16)))
$(eval $(call integrator_run,test1,ode23_planar_0,$(ode23),5e-5,1.,$(test1_planar) $(call every,2)))
$(eval $(call integrator_run,test1,ode23_planar_1,$(ode23),2.5e-5,1.,$(test1_planar) $(call every,4)))
$(eval $(call integrator_run,test1,ode23_planar_2,$(ode23),1.25e-5,1.,$(test1_planar) $(call every,8)))
$(eval $(call integrator_run,test1,ode23_planar_3,$(ode23),6.25e-6,1.,$(test1_planar) $(call every,16)))
$(eval $(call integrator_run,test1,ode45_3D_0,$(ode45),1e-4,1.))
$(eval $(call integrator_run,test1,ode45_3D_1,$(ode45),5e-5,1.,$(call every,2)))
$(eval $(call integrator_run,test1,ode45_3D_2,$(ode45),2.5e-5,1.,$(call every,4)))
$(eval $(call integrator_run,test1,ode45_3D_3,$(ode45),1.25e-5,1.,$(call every,8)))
$(eval $(call integrator_run,test1,ode45_planar_0,$(ode45),1e-4,1.,$(test1_planar)))
$(eval $(call integrator_run,test1,ode45_planar_1,$(ode45),5e-5,1.,$(test1_planar) $(call every,2)))
$(eval $(call integrator_run,test1,ode45_planar_2,$(ode45),2.5e-5,1.,$(test1_planar) $(call every,4)))
$(eval $(call integrator_run,test1,ode45_planar_3,$(ode45),1.25e-5,1.,$(test1_planar) $(call every,8)))
# test 1, mesh: the 3D energy error of the element, from rest (the same start on every mesh), a rectangle whose two
# bending stiffnesses differ by 2 and a dead tip force in x and z, so that the motion leaves the plane; LeapFrog with
# the step proportional to the element size, output about every 1e-3
test1_mesh = -p "model.model.rodMesh.child.material.cross_section='rectangle'" \
	-p "model.model.rodMesh.child.material.side_length=[0.1,0.07071067811865475]" \
	-p "model.model.force.nodeGroups=['free','free']" -p "model.model.force.dofs=['dx','dz']" \
	-p "model.model.force.factors=[1.,0.5]" -p "model.model.init.veloVals=[0.,0.]"
$(eval $(call integrator_run,test1,mesh_8,$(leapfrog),1.25e-5,1.,$(test1_mesh) -p Input.input.onelab.Elements=8. -p "Output.sampling.sampleWhen='i % 80 < 1'"))
$(eval $(call integrator_run,test1,mesh_16,$(leapfrog),6.25e-6,1.,$(test1_mesh) -p Input.input.onelab.Elements=16. -p "Output.sampling.sampleWhen='i % 160 < 1'"))
$(eval $(call integrator_run,test1,mesh_32,$(leapfrog),3.125e-6,1.,$(test1_mesh) -p Input.input.onelab.Elements=32. -p "Output.sampling.sampleWhen='i % 320 < 1'"))

# test 2, axial wave over three cycles: each integrator at about the same accuracy per cost, with the consistent and
# (_lumped) the lumped mass
$(eval $(call integrator_run,test2,LeapFrog,$(leapfrog),1e-3,12.))
$(eval $(call integrator_run,test2,Milne,$(milne),2.5e-4,12.))
$(eval $(call integrator_run,test2,ode23,$(ode23),1e-3,12.))
$(eval $(call integrator_run,test2,ode45,$(ode45),2e-3,12.))
$(eval $(call integrator_run,test2,LeapFrog_lumped,$(leapfrog),1e-3,12.,$(lumped)))
$(eval $(call integrator_run,test2,Milne_lumped,$(milne),2.5e-4,12.,$(lumped)))
$(eval $(call integrator_run,test2,ode23_lumped,$(ode23),1e-3,12.,$(lumped)))
$(eval $(call integrator_run,test2,ode45_lumped,$(ode45),2e-3,12.,$(lumped)))

# test 2 with cflFactor: LeapFrog takes the step cflFactor x critical step (stability limit / omega; deltaTime is
# ignored), the adaptive schemes stay at or below it (cap_*: with a precision so loose that the limit sets the step).
# The input pins minDTime and maxDTime, which would bound that step: they are set wide. Ends at the first step after t = 11.99.
# $(call cfl_run,<run>,<integrator>,<cflFactor>,<further -p settings>,<|| true for a run that is meant to blow up>)
# Above the limit the run may stop with an error (see its .log): make does not report it, the script judges the output
define cfl_run
tests/integrator/test2/result.pdf: tests/integrator/test2/$(1).csv
tests/integrator/test2/$(1).csv: $(program) tests/integrator/test2.pro $(integrator_inputs)
	@$(RM_R) $$@ $$(@:.csv=_state.gz) $$(@:.csv=_visual)
	@$(MKDIR_P) $$(@D)
	-@$(program) tests/integrator/test2.pro $(2) -p Solver.integrator.cflFactor=$(3) -p Solver.integrator.minDTime=0. \
		-p Solver.integrator.maxDTime=1. -p "control.runWhile='t < 11.99'" -p "Output.sampling.file='$$@'" $(4) \
		$(if $(PARAVIEW),$(integrator_paraview)) > $$(@:.csv=.log) $(5)
endef

$(eval $(call cfl_run,cfl_099,$(leapfrog),0.99))
$(eval $(call cfl_run,cfl_101,$(leapfrog),1.01,,|| true))
$(eval $(call cfl_run,cfl_099_lumped,$(leapfrog),0.99,$(lumped)))
$(eval $(call cfl_run,cfl_100_lumped,$(leapfrog),1.0,$(lumped)))
$(eval $(call cfl_run,cfl_101_lumped,$(leapfrog),1.01,$(lumped),|| true))
loose = -p Solver.integrator.precision=1e6
$(eval $(call cfl_run,cap_Milne,$(milne),0.99,$(loose)))
$(eval $(call cfl_run,cap_ode23,$(ode23),0.99,$(loose)))
$(eval $(call cfl_run,cap_ode45,$(ode45),0.99,$(loose)))

# test 3, eigenfrequencies over ten periods of the first Timoshenko mode, 2 pi 10 / w_1: each integrator on 16 elements (stubby),
# and LeapFrog on 32 and 64 elements for the convergence with the mesh; consistent and (_lumped) lumped mass; output every 2e-3
# (more than 30 samples per period of the second mode)
test3_slender = -p model.model.rodMesh.child.material.radius=0.02
test3_stubby = -p model.model.rodMesh.child.material.radius=0.1
test3_slender_end = 17.88651121317495
test3_stubby_end = 3.6542784244207325
test3_32 = -p Input.input.onelab.Elements=32.
test3_64 = -p Input.input.onelab.Elements=64.
$(eval $(call integrator_run,test3,slender_LeapFrog,$(leapfrog),2.5e-4,$(test3_slender_end),$(test3_slender) $(call every,8)))
$(eval $(call integrator_run,test3,slender_LeapFrog_32,$(leapfrog),1.25e-4,$(test3_slender_end),$(test3_slender) $(test3_32) $(call every,16)))
$(eval $(call integrator_run,test3,slender_LeapFrog_64,$(leapfrog),6.25e-5,$(test3_slender_end),$(test3_slender) $(test3_64) $(call every,32)))
$(eval $(call integrator_run,test3,stubby_LeapFrog,$(leapfrog),2.5e-4,$(test3_stubby_end),$(test3_stubby) $(call every,8)))
$(eval $(call integrator_run,test3,stubby_Milne,$(milne),1e-4,$(test3_stubby_end),$(test3_stubby) $(call every,20)))
$(eval $(call integrator_run,test3,stubby_ode23,$(ode23),2.5e-4,$(test3_stubby_end),$(test3_stubby) $(call every,8)))
$(eval $(call integrator_run,test3,stubby_ode45,$(ode45),1.25e-4,$(test3_stubby_end),$(test3_stubby) $(call every,16)))
$(eval $(call integrator_run,test3,stubby_LeapFrog_32,$(leapfrog),1.25e-4,$(test3_stubby_end),$(test3_stubby) $(test3_32) $(call every,16)))
$(eval $(call integrator_run,test3,stubby_LeapFrog_64,$(leapfrog),6.25e-5,$(test3_stubby_end),$(test3_stubby) $(test3_64) $(call every,32)))
$(eval $(call integrator_run,test3,slender_LeapFrog_lumped,$(leapfrog),2.5e-4,$(test3_slender_end),$(test3_slender) $(lumped) $(call every,8)))
$(eval $(call integrator_run,test3,slender_LeapFrog_32_lumped,$(leapfrog),1.25e-4,$(test3_slender_end),$(test3_slender) $(test3_32) $(lumped) $(call every,16)))
$(eval $(call integrator_run,test3,slender_LeapFrog_64_lumped,$(leapfrog),6.25e-5,$(test3_slender_end),$(test3_slender) $(test3_64) $(lumped) $(call every,32)))
$(eval $(call integrator_run,test3,stubby_LeapFrog_lumped,$(leapfrog),2.5e-4,$(test3_stubby_end),$(test3_stubby) $(lumped) $(call every,8)))
$(eval $(call integrator_run,test3,stubby_Milne_lumped,$(milne),1e-4,$(test3_stubby_end),$(test3_stubby) $(lumped) $(call every,20)))
$(eval $(call integrator_run,test3,stubby_ode23_lumped,$(ode23),2.5e-4,$(test3_stubby_end),$(test3_stubby) $(lumped) $(call every,8)))
$(eval $(call integrator_run,test3,stubby_ode45_lumped,$(ode45),1.25e-4,$(test3_stubby_end),$(test3_stubby) $(lumped) $(call every,16)))
$(eval $(call integrator_run,test3,stubby_LeapFrog_32_lumped,$(leapfrog),1.25e-4,$(test3_stubby_end),$(test3_stubby) $(test3_32) $(lumped) $(call every,16)))
$(eval $(call integrator_run,test3,stubby_LeapFrog_64_lumped,$(leapfrog),6.25e-5,$(test3_stubby_end),$(test3_stubby) $(test3_64) $(lumped) $(call every,32)))

# test 4, freely spinning body of Krysl, Endres (2005), Sect. 4.1, to t = 100: LeapFrog at four steps for the order;
# output every 0.01, i.e. every 0.01 / step steps
test4_every_10 = -p "Output.sampling.sampleWhen='i % 10 < 1'"
$(eval $(call integrator_run,test4,LeapFrog_0,$(leapfrog),1e-3,100.,$(test4_every_10)))
$(eval $(call integrator_run,test4,LeapFrog_1,$(leapfrog),5e-4,100.,-p "Output.sampling.sampleWhen='i % 20 < 1'"))
$(eval $(call integrator_run,test4,LeapFrog_2,$(leapfrog),2.5e-4,100.,-p "Output.sampling.sampleWhen='i % 40 < 1'"))
$(eval $(call integrator_run,test4,LeapFrog_3,$(leapfrog),1.25e-4,100.,-p "Output.sampling.sampleWhen='i % 80 < 1'"))
$(eval $(call integrator_run,test4,Milne,$(milne),2.5e-4,100.,-p "Output.sampling.sampleWhen='i % 40 < 1'"))
$(eval $(call integrator_run,test4,ode23,$(ode23),1e-3,100.,$(test4_every_10)))
$(eval $(call integrator_run,test4,ode45,$(ode45),1e-3,100.,$(test4_every_10)))

# test 5, pure rotation of Holzinger, Gerstmayr (2021), Sect. 7.1.2, to t = 100, output every 1e-2
$(eval $(call integrator_run,test5,LeapFrog,$(leapfrog),1e-3,100.,$(call every,10)))
$(eval $(call integrator_run,test5,Milne,$(milne),2.5e-4,100.,$(call every,40)))
$(eval $(call integrator_run,test5,ode23,$(ode23),1e-3,100.,$(call every,10)))
$(eval $(call integrator_run,test5,ode45,$(ode45),1e-3,100.,$(call every,10)))

# test 6, flying spaghetti of Kinon, Eugster, Betsch (2026), Sect. 6.1, to t = 15, with the state of all nodes for the
# momenta; LeapFrog also at five steps to t = 5.01 for the order at t = 5, without the state, output every 1e-3
test6_state = -p "Output.state.file='$$(@:.csv=_state.gz)'"
test6_no_state = -p "Output.state.type='None'"
$(eval $(call integrator_run,test6,LeapFrog,$(leapfrog),1e-3,15.,$(test6_state)))
$(eval $(call integrator_run,test6,Milne,$(milne),2.5e-4,15.,$(test6_state)))
$(eval $(call integrator_run,test6,ode23,$(ode23),1e-3,15.,$(test6_state)))
$(eval $(call integrator_run,test6,ode45,$(ode45),1e-3,15.,$(test6_state)))
$(eval $(call integrator_run,test6,LeapFrog_0,$(leapfrog),1e-3,5.01,$(test6_no_state) $(call every,1)))
$(eval $(call integrator_run,test6,LeapFrog_1,$(leapfrog),5e-4,5.01,$(test6_no_state) $(call every,2)))
$(eval $(call integrator_run,test6,LeapFrog_2,$(leapfrog),2.5e-4,5.01,$(test6_no_state) $(call every,4)))
$(eval $(call integrator_run,test6,LeapFrog_3,$(leapfrog),1.25e-4,5.01,$(test6_no_state) $(call every,8)))
$(eval $(call integrator_run,test6,LeapFrog_4,$(leapfrog),6.25e-5,5.01,$(test6_no_state) $(call every,16)))

# test 7, damped axial wave over one cycle: LeapFrog just below and above its critical step with damping
test7_cfl = -p Solver.integrator.minDTime=0. -p Solver.integrator.maxDTime=1. -p Solver.integrator.cflFactor=$(1)
$(eval $(call integrator_run,test7,LeapFrog,$(leapfrog),2.5e-4,4.,$(call test7_cfl,0.99)))
$(eval $(call integrator_run,test7,cfl_101,$(leapfrog),2.5e-4,4.,$(call test7_cfl,1.01),|| true))
$(eval $(call integrator_run,test7,Milne,$(milne),2.5e-4,4.))
$(eval $(call integrator_run,test7,ode23,$(ode23),2.5e-4,4.))
$(eval $(call integrator_run,test7,ode45,$(ode45),2.5e-4,4.))

# CLEAN UP THE TESTS
clean-tests:
	@$(RM_R) tests/beam/test*/	
	@$(RM_R) tests/transient/test*/
	@$(RM_R) tests/plastic/test*/
	@$(RM_R) tests/contact/test*/
	@$(RM_R) tests/integrator/test*/
	@$(RM) tests/*.png
