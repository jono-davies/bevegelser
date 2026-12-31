// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// What Weder tells an expander at its right, once a sample: the weather as
// it holds it, with more than its jacks carry. No Rack code.
#pragma once
#include "Outdoors.hpp"
#include <cstdint>

namespace weder {

// Under a day of this many seconds the hours go by too fast to be followed.
const float HOURS_HEARD_FROM = 120.f;

struct Told {
	uint32_t serial = 0; // one more with each message, so an old one is not read twice
	Air air;
	double time = 0.0;      // days from 1 January 1772
	float dayLength = 4.f;  // seconds
	bool running = true;
};

} // namespace weder
