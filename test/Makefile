# Engine tests. `make` builds and runs them all.
# test_engine has no dependencies. test_json uses jansson from the Rack SDK.
RACK_DIR ?= $(HOME)/Rack-SDK
CXX ?= c++
CXXFLAGS += -std=c++11 -O2 -Wall -Wextra -I../src/core
BUILD := build

ENGINE_SRC := ../src/core/Compiled.cpp ../src/core/Engine.cpp
ENGINE_HDR := $(wildcard ../src/core/*.hpp) check.hpp

all: engine json guthan endebyrdnes hearm hearmvoices resonans blandan brecan snaed swearm stilk draen folm bede wanian stefn stede brosnian eft scraef weder outdoors aethm windhearpe woh belhring tid wrixl ryne grund salm piob skiddaw sweng sith sife

engine: $(BUILD)/test_engine
	./$(BUILD)/test_engine

json: $(BUILD)/test_json
	DYLD_LIBRARY_PATH=$(RACK_DIR) LD_LIBRARY_PATH=$(RACK_DIR) ./$(BUILD)/test_json

$(BUILD)/test_engine: test_engine.cpp $(ENGINE_SRC) $(ENGINE_HDR)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_engine.cpp $(ENGINE_SRC)

$(BUILD)/test_json: test_json.cpp ../src/core/SongJson.cpp $(ENGINE_SRC) $(ENGINE_HDR)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -I$(RACK_DIR)/dep/include -o $@ test_json.cpp ../src/core/SongJson.cpp $(ENGINE_SRC) \
		-L$(RACK_DIR) -lRack -Wl,-rpath,$(RACK_DIR)

guthan: $(BUILD)/test_guthan
	./$(BUILD)/test_guthan

$(BUILD)/test_guthan: test_guthan.cpp ../src/voice/Guthan.cpp ../src/voice/Guthan.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_guthan.cpp ../src/voice/Guthan.cpp

endebyrdnes: $(BUILD)/test_endebyrdnes
	./$(BUILD)/test_endebyrdnes

$(BUILD)/test_endebyrdnes: test_endebyrdnes.cpp ../src/seq/Endebyrdnes.cpp ../src/seq/Endebyrdnes.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_endebyrdnes.cpp ../src/seq/Endebyrdnes.cpp

hearm: $(BUILD)/test_hearm
	./$(BUILD)/test_hearm

$(BUILD)/test_hearm: test_hearm.cpp ../src/drum/Hearm.cpp ../src/drum/Hearm.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_hearm.cpp ../src/drum/Hearm.cpp

hearmvoices: $(BUILD)/test_hearmvoices
	./$(BUILD)/test_hearmvoices

$(BUILD)/test_hearmvoices: test_hearmvoices.cpp ../src/drum/HearmVoices.cpp ../src/drum/HearmVoices.hpp ../src/drum/Hearm.cpp ../src/drum/Hearm.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_hearmvoices.cpp ../src/drum/HearmVoices.cpp ../src/drum/Hearm.cpp

resonans: $(BUILD)/test_resonans
	./$(BUILD)/test_resonans

$(BUILD)/test_resonans: test_resonans.cpp ../src/resonator/Resonans.cpp ../src/resonator/Resonans.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_resonans.cpp ../src/resonator/Resonans.cpp

blandan: $(BUILD)/test_blandan
	./$(BUILD)/test_blandan

$(BUILD)/test_blandan: test_blandan.cpp ../src/mixer/Blandan.cpp ../src/mixer/Blandan.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_blandan.cpp ../src/mixer/Blandan.cpp

brecan: $(BUILD)/test_brecan
	./$(BUILD)/test_brecan

$(BUILD)/test_brecan: test_brecan.cpp ../src/drive/Brecan.cpp ../src/drive/Brecan.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_brecan.cpp ../src/drive/Brecan.cpp

snaed: $(BUILD)/test_snaed
	./$(BUILD)/test_snaed

$(BUILD)/test_snaed: test_snaed.cpp ../src/sampler/Snaed.cpp ../src/sampler/Snaed.hpp ../src/sampler/SampleFile.cpp ../src/sampler/SampleFile.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_snaed.cpp ../src/sampler/Snaed.cpp ../src/sampler/SampleFile.cpp

swearm: $(BUILD)/test_swearm
	./$(BUILD)/test_swearm

$(BUILD)/test_swearm: test_swearm.cpp ../src/swarm/Swearm.cpp ../src/swarm/Swearm.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_swearm.cpp ../src/swarm/Swearm.cpp

draen: $(BUILD)/test_draen
	./$(BUILD)/test_draen

$(BUILD)/test_draen: test_draen.cpp ../src/drone/Draen.cpp ../src/drone/Draen.hpp check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_draen.cpp ../src/drone/Draen.cpp

folm: $(BUILD)/test_folm
	./$(BUILD)/test_folm

$(BUILD)/test_folm: test_folm.cpp ../src/folm/Folm.cpp ../src/folm/Folm.hpp ../src/drone/Draen.cpp ../src/drone/Draen.hpp check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_folm.cpp ../src/folm/Folm.cpp ../src/drone/Draen.cpp

bede: $(BUILD)/test_bede
	./$(BUILD)/test_bede

$(BUILD)/test_bede: test_bede.cpp ../src/bede/Bede.cpp ../src/bede/Bede.hpp check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_bede.cpp ../src/bede/Bede.cpp

wanian: $(BUILD)/test_wanian
	./$(BUILD)/test_wanian

$(BUILD)/test_wanian: test_wanian.cpp ../src/wanian/Wanian.cpp ../src/wanian/Wanian.hpp check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_wanian.cpp ../src/wanian/Wanian.cpp

clean:
	rm -rf $(BUILD)

stefn: $(BUILD)/test_stefn
	./$(BUILD)/test_stefn

$(BUILD)/test_stefn: test_stefn.cpp ../src/stefn/Text.cpp ../src/stefn/Text.hpp ../src/stefn/Voice.cpp ../src/stefn/Voice.hpp check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_stefn.cpp ../src/stefn/Text.cpp ../src/stefn/Voice.cpp

STEDE_SRC = ../src/stede/Convolver.cpp ../src/stede/Room.cpp ../src/stede/Reverb.cpp
STEDE_HDR = ../src/stede/Convolver.hpp ../src/stede/Room.hpp ../src/stede/Reverb.hpp

stede: $(BUILD)/test_stede
	./$(BUILD)/test_stede

$(BUILD)/test_stede: test_stede.cpp $(STEDE_SRC) $(STEDE_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_stede.cpp $(STEDE_SRC)

BROSNIAN_SRC = ../src/brosnian/Tape.cpp ../src/brosnian/Oxide.cpp ../src/brosnian/Looper.cpp
BROSNIAN_HDR = ../src/brosnian/Tape.hpp ../src/brosnian/Oxide.hpp ../src/brosnian/Looper.hpp

brosnian: $(BUILD)/test_brosnian
	./$(BUILD)/test_brosnian

$(BUILD)/test_brosnian: test_brosnian.cpp $(BROSNIAN_SRC) $(BROSNIAN_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_brosnian.cpp $(BROSNIAN_SRC)

EFT_SRC = ../src/eft/Ladder.cpp ../src/eft/Parts.cpp ../src/eft/Echoes.cpp ../src/drone/Draen.cpp ../src/wanian/Wanian.cpp
EFT_HDR = ../src/eft/Ladder.hpp ../src/eft/Parts.hpp ../src/eft/Echoes.hpp ../src/drone/Draen.hpp ../src/wanian/Wanian.hpp

eft: $(BUILD)/test_eft
	./$(BUILD)/test_eft

$(BUILD)/test_eft: test_eft.cpp $(EFT_SRC) $(EFT_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_eft.cpp $(EFT_SRC)

SCRAEF_SRC = ../src/scraef/Tank.cpp ../src/eft/Parts.cpp ../src/wanian/Wanian.cpp
SCRAEF_HDR = ../src/scraef/Tank.hpp ../src/eft/Parts.hpp ../src/wanian/Wanian.hpp

scraef: $(BUILD)/test_scraef
	./$(BUILD)/test_scraef

$(BUILD)/test_scraef: test_scraef.cpp $(SCRAEF_SRC) $(SCRAEF_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_scraef.cpp $(SCRAEF_SRC)

WEDER_SRC = ../src/weder/Record.cpp ../src/weder/Weather.cpp
WEDER_HDR = ../src/weder/Record.hpp ../src/weder/Weather.hpp

weder: $(BUILD)/test_weder
	./$(BUILD)/test_weder

$(BUILD)/test_weder: test_weder.cpp $(WEDER_SRC) $(WEDER_HDR) check.hpp ../res/weder/weder.bin
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_weder.cpp $(WEDER_SRC)

OUTDOORS_SRC = ../src/weder/Outdoors.cpp ../src/weder/Birds.cpp
OUTDOORS_HDR = ../src/weder/Outdoors.hpp ../src/weder/Record.hpp

outdoors: $(BUILD)/test_outdoors
	./$(BUILD)/test_outdoors

$(BUILD)/test_outdoors: test_outdoors.cpp $(OUTDOORS_SRC) $(OUTDOORS_HDR)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_outdoors.cpp $(OUTDOORS_SRC)

AETHM_SRC = ../src/aethm/Choir.cpp
AETHM_HDR = ../src/aethm/Choir.hpp

aethm: $(BUILD)/test_aethm
	./$(BUILD)/test_aethm

$(BUILD)/test_aethm: test_aethm.cpp $(AETHM_SRC) $(AETHM_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_aethm.cpp $(AETHM_SRC)

WINDHEARPE_SRC = ../src/windhearpe/Harp.cpp
WINDHEARPE_HDR = ../src/windhearpe/Harp.hpp

windhearpe: $(BUILD)/test_windhearpe
	./$(BUILD)/test_windhearpe

$(BUILD)/test_windhearpe: test_windhearpe.cpp $(WINDHEARPE_SRC) $(WINDHEARPE_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_windhearpe.cpp $(WINDHEARPE_SRC)

WOH_SRC = ../src/woh/Machine.cpp
WOH_HDR = ../src/woh/Machine.hpp

woh: $(BUILD)/test_woh
	./$(BUILD)/test_woh

$(BUILD)/test_woh: test_woh.cpp $(WOH_SRC) $(WOH_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_woh.cpp $(WOH_SRC)

BELHRING_SRC = ../src/belhring/Ring.cpp
BELHRING_HDR = ../src/belhring/Ring.hpp

belhring: $(BUILD)/test_belhring
	./$(BUILD)/test_belhring

$(BUILD)/test_belhring: test_belhring.cpp $(BELHRING_SRC) $(BELHRING_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_belhring.cpp $(BELHRING_SRC)

TID_SRC = ../src/tid/Player.cpp
TID_HDR = ../src/tid/Player.hpp

tid: $(BUILD)/test_tid
	./$(BUILD)/test_tid

$(BUILD)/test_tid: test_tid.cpp $(TID_SRC) $(TID_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_tid.cpp $(TID_SRC)

WRIXL_SRC = ../src/wrixl/Bank.cpp
WRIXL_HDR = ../src/wrixl/Bank.hpp

wrixl: $(BUILD)/test_wrixl
	./$(BUILD)/test_wrixl

$(BUILD)/test_wrixl: test_wrixl.cpp $(WRIXL_SRC) $(WRIXL_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_wrixl.cpp $(WRIXL_SRC)

RYNE_SRC = ../src/ryne/Canon.cpp
RYNE_HDR = ../src/ryne/Canon.hpp

ryne: $(BUILD)/test_ryne
	./$(BUILD)/test_ryne

$(BUILD)/test_ryne: test_ryne.cpp $(RYNE_SRC) $(RYNE_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_ryne.cpp $(RYNE_SRC)

GRUND_SRC = ../src/grund/Voice.cpp
GRUND_HDR = ../src/grund/Voice.hpp

grund: $(BUILD)/test_grund
	./$(BUILD)/test_grund

$(BUILD)/test_grund: test_grund.cpp $(GRUND_SRC) $(GRUND_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_grund.cpp $(GRUND_SRC)

SKIDDAW_SRC = ../src/skiddaw/Stones.cpp
SKIDDAW_HDR = ../src/skiddaw/Stones.hpp

skiddaw: $(BUILD)/test_skiddaw
	./$(BUILD)/test_skiddaw

$(BUILD)/test_skiddaw: test_skiddaw.cpp $(SKIDDAW_SRC) $(SKIDDAW_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_skiddaw.cpp $(SKIDDAW_SRC)

SWENG_SRC = ../src/sweng/Chain.cpp
SWENG_HDR = ../src/sweng/Chain.hpp

sweng: $(BUILD)/test_sweng
	./$(BUILD)/test_sweng

$(BUILD)/test_sweng: test_sweng.cpp $(SWENG_SRC) $(SWENG_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_sweng.cpp $(SWENG_SRC)

SITH_SRC = ../src/sith/Round.cpp
SITH_HDR = ../src/sith/Round.hpp

sith: $(BUILD)/test_sith
	./$(BUILD)/test_sith

$(BUILD)/test_sith: test_sith.cpp $(SITH_SRC) $(SITH_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_sith.cpp $(SITH_SRC)

SIFE_SRC = ../src/sife/Sieve.cpp
SIFE_HDR = ../src/sife/Sieve.hpp

sife: $(BUILD)/test_sife
	./$(BUILD)/test_sife

$(BUILD)/test_sife: test_sife.cpp $(SIFE_SRC) $(SIFE_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_sife.cpp $(SIFE_SRC)

SALM_SRC = ../src/salm/Lining.cpp
SALM_HDR = ../src/salm/Lining.hpp

salm: $(BUILD)/test_salm
	./$(BUILD)/test_salm

$(BUILD)/test_salm: test_salm.cpp $(SALM_SRC) $(SALM_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_salm.cpp $(SALM_SRC)

PIOB_SRC = ../src/piob/Pipes.cpp
PIOB_HDR = ../src/piob/Pipes.hpp

piob: $(BUILD)/test_piob
	./$(BUILD)/test_piob

$(BUILD)/test_piob: test_piob.cpp $(PIOB_SRC) $(PIOB_HDR) check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_piob.cpp $(PIOB_SRC)

.PHONY: all engine json guthan endebyrdnes hearm outdoors resonans blandan brecan snaed swearm stilk draen folm bede wanian stefn stede brosnian eft scraef weder aethm windhearpe woh belhring tid wrixl ryne grund salm piob skiddaw sweng sith sife clean

stilk: $(BUILD)/test_stilk
	./$(BUILD)/test_stilk

$(BUILD)/test_stilk: test_stilk.cpp ../src/recorder/Stilk.cpp ../src/recorder/Stilk.hpp ../src/sampler/SampleFile.cpp ../src/sampler/SampleFile.hpp check.hpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test_stilk.cpp ../src/recorder/Stilk.cpp ../src/sampler/SampleFile.cpp
