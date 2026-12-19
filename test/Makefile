# Engine tests. `make` builds and runs both.
# test_engine has no dependencies. test_json uses jansson from the Rack SDK.
RACK_DIR ?= $(HOME)/Rack-SDK
CXX ?= c++
CXXFLAGS += -std=c++11 -O2 -Wall -Wextra -I../src/core
BUILD := build

ENGINE_SRC := ../src/core/Compiled.cpp ../src/core/Engine.cpp
ENGINE_HDR := $(wildcard ../src/core/*.hpp) check.hpp

all: engine json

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

clean:
	rm -rf $(BUILD)

.PHONY: all engine json clean
