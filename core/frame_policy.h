#pragma once
#include "diagnostics.h"
namespace diag {
bool apply_policy(const CaptureConfig&, const ActiveFormat&, FrameRecord&, const unsigned char*,
                  Diagnostics&);
}
