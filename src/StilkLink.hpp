// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// What Blandan hands to a Stilk standing beside it, every sample.
#pragma once
#include "recorder/Stilk.hpp"

struct StilkLink {
	uint32_t count = 0;     // goes up by one with every sample handed over
	float sampleRate = 0.f;
	stilk::Moment moment;
};

#ifdef MOVEMENTS_SELFTEST
// The self-test runs both modules itself, off the engine: the mixer then
// writes straight to where the recorder reads.
extern bool stilkDirect;
#endif
