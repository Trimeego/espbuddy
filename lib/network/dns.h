// Answers every name lookup with one address, which makes phones open the setup page by themselves.
#pragma once
#include <cstddef>
#include <cstdint>

// Turns the query in `packet` into its reply. Returns the new size, or 0 to ignore it. `room` is the size of the buffer.
size_t answer_dns(uint8_t *packet, size_t size, size_t room, const uint8_t (&address)[4]);
