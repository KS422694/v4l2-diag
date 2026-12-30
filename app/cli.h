#pragma once
#include "core/types.h"
namespace diag {
enum class Command { help, probe, run };
Command parse(const std::vector<std::string>& args, CaptureConfig& config);
const char* usage();
} // namespace diag
