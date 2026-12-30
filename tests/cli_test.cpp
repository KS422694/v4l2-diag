#include "app/cli.h"
#include "check.h"
#include <stdexcept>
using namespace diag;
int main() {
    CaptureConfig c;
    CHECK(
        parse({"run", "--device", "test", "--out", "test", "--mode", "skip", "--skip-every", "10"},
              c) == Command::run);
    CHECK(c.skip_every == 10 && c.duration == 120 && c.fps == 30 && c.width == 640 &&
          c.height == 480);
    using Args = std::vector<std::string>;
    for (auto args :
         std::vector<Args>{{},
                           {"run"},
                           {"probe", "--device", "x", "--fps", "20"},
                           {"run", "--device", "a", "--mode", "hold"},
                           {"run", "--device", "a", "--buffers", "1"},
                           {"run", "--device", "a", "--hold-ms", "12"},
                           {"run", "--device", "a", "--width", "0"},
                           {"run", "--device", "a", "--fps", "-2"},
                           {"run", "--device", "a", "--fps", "30x"},
                           {"run", "--device", "a", "--fps", "4294967296"},
                           {"run", "--device", "a", "--unknown", "1"},
                           {"run", "--device", "a", "--device", "b"},
                           {"run", "--device", "a", "--mode", "skip", "--hold-ms", "2"}}) {
        CaptureConfig reject;
        try {
            parse(args, reject);
            CHECK(false);
        } catch (const std::invalid_argument&) {
        }
    }
}
