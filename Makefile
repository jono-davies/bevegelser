# Raskeld Modular (Bevegelser) — VCV Rack 2 plugin.
#   make            build the plugin
#   make install    build and copy it into your Rack plugins folder
#   make -C test    run the engine tests
RACK_DIR ?= $(HOME)/Rack-SDK

FLAGS += -Isrc
CFLAGS +=
CXXFLAGS +=
LDFLAGS +=

# `make SELFTEST=1` builds in the scripted UI self-test (see src/SelfTest.cpp), and has Guthan, Brecan, Snæd, Swearm, Dræn,
# Endebyrdnes, Hearm, Resonans and Blandan drive their own process() once and log the result to the Rack user folder. Not for release.
ifdef SELFTEST
	FLAGS += -DMOVEMENTS_SELFTEST
endif

SOURCES += $(wildcard src/*.cpp)
SOURCES += $(wildcard src/core/*.cpp)
SOURCES += $(wildcard src/voice/*.cpp)
SOURCES += $(wildcard src/seq/*.cpp)
SOURCES += $(wildcard src/drum/*.cpp)
SOURCES += $(wildcard src/resonator/*.cpp)
SOURCES += $(wildcard src/mixer/*.cpp)
SOURCES += $(wildcard src/drive/*.cpp)
SOURCES += $(wildcard src/sampler/*.cpp)
SOURCES += $(wildcard src/swarm/*.cpp)
SOURCES += $(wildcard src/recorder/*.cpp)
SOURCES += $(wildcard src/drone/*.cpp)
SOURCES += $(wildcard src/folm/*.cpp)
SOURCES += $(wildcard src/bede/*.cpp)
SOURCES += $(wildcard src/wanian/*.cpp)
SOURCES += $(wildcard src/stefn/*.cpp)
SOURCES += $(wildcard src/stede/*.cpp)
SOURCES += $(wildcard src/brosnian/*.cpp)
SOURCES += $(wildcard src/eft/*.cpp)
SOURCES += $(wildcard src/scraef/*.cpp)
SOURCES += $(wildcard src/weder/*.cpp)
SOURCES += $(wildcard src/aethm/*.cpp)
SOURCES += $(wildcard src/windhearpe/*.cpp)
SOURCES += $(wildcard src/woh/*.cpp)
SOURCES += $(wildcard src/belhring/*.cpp)
SOURCES += $(wildcard src/tid/*.cpp)
SOURCES += $(wildcard src/wrixl/*.cpp)
SOURCES += $(wildcard src/ryne/*.cpp)
SOURCES += $(wildcard src/grund/*.cpp)
SOURCES += $(wildcard src/salm/*.cpp)
SOURCES += $(wildcard src/piob/*.cpp)
SOURCES += $(wildcard src/skiddaw/*.cpp)
SOURCES += $(wildcard src/sweng/*.cpp)
SOURCES += $(wildcard src/sith/*.cpp)
SOURCES += $(wildcard src/sife/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

include $(RACK_DIR)/plugin.mk
