#pragma once
// Optional local measurements. Item classification credit to KLVS and Z-ROX.
// No scan, template, donor table or include file is needed at compile time.
struct UnColour { uint32_t item, variant; int priority, r, g, b; };
std::vector<UnColour> UN_SKIN;
