#pragma once

// U11: images written to files (`ikizama-gui --screenshot`), U12: and read (the snapshots of the tests).
#include "render/image.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui {

// Writes the image as a PNG file (path in UTF-8); false with error set when it cannot.
bool writePng(const Image& image, const std::string& path, std::string& error);
// U12b: the image as the bytes of a PNG file (the screenshots of the MCP server); nullopt with error set when it cannot.
[[nodiscard]] std::optional<std::vector<std::uint8_t>> encodePng(const Image& image, std::string& error);
// U12: reads a PNG file (path in UTF-8); nullopt with error set when it cannot.
[[nodiscard]] std::optional<Image> readPng(const std::string& path, std::string& error);

} // namespace ikizama::gui
