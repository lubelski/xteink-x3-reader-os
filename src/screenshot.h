// Saves what is on the screen to the card as a PNG, upright, one bit a dot.
#pragma once
#include <stdint.h>

#include <string>

namespace screenshot {

extern const char* const kFolder;  // "/screenshots", at the top of the card

// `frame` is Canvas's, kFrameBytes long. Writes the next free /screenshots/x3-NNNN.png and
// returns its path, or "" if the card did not take it.
std::string save(const uint8_t* frame);

}  // namespace screenshot
