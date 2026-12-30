#pragma once
#include "capture_session.h"
#include <filesystem>
namespace diag {
std::filesystem::path create_session(const std::string&);
int write_report(const std::filesystem::path&, const CaptureConfig&, const CaptureSession&);
} // namespace diag
