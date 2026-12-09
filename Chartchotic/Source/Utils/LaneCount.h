#pragma once

// Apart from ChartTypes.h so DrawingConstants.h can size its draw grid from it: ChartTypes.h
// pulls DrawingConstants.h in before it gets this far.

// Max playable columns: 4-lane uses 0-6; elite uses kick(0) + 8 hand lanes(1-8) + kick2x(9) + stomp(10) + splash(11)
constexpr unsigned int LANE_COUNT = 12;
