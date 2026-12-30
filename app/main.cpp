#include "cli.h"
#include "core/report_writer.h"
#include <iostream>
#include <cstring>
#include <cerrno>
namespace {
volatile sig_atomic_t stop_signal = 0;
void request_stop(int sig) {
    stop_signal = sig;
}
} // namespace
int main(int argc, char** argv) {
    using namespace diag;
    CaptureConfig config;
    System os;
    try {
        auto cmd = parse({argv + 1, argv + argc}, config);
        if (cmd == Command::help) {
            std::cout << usage();
            return 0;
        }
        if (cmd == Command::probe)
            return probe(os, config.device);
        struct sigaction action {};
        action.sa_handler = request_stop;
        sigemptyset(&action.sa_mask);
        if (sigaction(SIGINT, &action, nullptr) || sigaction(SIGTERM, &action, nullptr)) {
            int err = errno;
            std::cerr << "sigaction errno=" << err << " " << strerror(err) << "\n";
            return 3;
        }
        auto dir = create_session(config.out);
        CaptureSession session(os, config, stop_signal);
        session.execute();
        return write_report(dir, config, session);
    } catch (const std::invalid_argument& e) {
        std::cerr << e.what() << "\n" << usage();
        return 2;
    } catch (const std::filesystem::filesystem_error& e) {
        std::cerr << "output errno=" << e.code().value() << " " << e.what() << "\n";
        return 5;
    } catch (const std::exception& e) {
        std::cerr << "session: " << e.what() << "\n";
        return 5;
    }
}
