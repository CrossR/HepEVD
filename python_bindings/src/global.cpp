//
// Global function for the HepEVD Python Bindings
//

// Standard includes
#include <csignal>
#include <iostream>

// Local Includes
#include "include/global.hpp"

namespace nb = nanobind;

namespace HepEVD_py {

// While the server is running, Python never gets a chance to handle signals
// (we are blocked in C++), so Ctrl+C etc. would do nothing.
//
// Instead, catch SIGINT and SIGTERM ourselves while the server runs, and use
// them to stop the server. Once it has stopped, restore the original handlers
// and re-raise the signal, so Python (or the default handler) deals with it as
// normal: e.g. Ctrl+C becomes a KeyboardInterrupt.
namespace {

volatile std::sig_atomic_t caughtSignal = 0;

// Only async-signal-safe work here: record the signal and stop the server,
// which just closes the listening socket.
extern "C" void handleSignal(int code) {
    caughtSignal = code;

    if (HepEVD::hepEVDServer != nullptr)
        HepEVD::hepEVDServer->stopServer();
}

} // namespace

void start_server(const int startState, const bool clearOnShow) {

    caughtSignal = 0;

    const auto oldIntHandler = std::signal(SIGINT, handleSignal);
    const auto oldTermHandler = std::signal(SIGTERM, handleSignal);

    HepEVD::startServer(startState, clearOnShow);

    if (oldIntHandler != SIG_ERR)
        std::signal(SIGINT, oldIntHandler);
    if (oldTermHandler != SIG_ERR)
        std::signal(SIGTERM, oldTermHandler);

    if (caughtSignal != 0) {
        std::cout << "HepEVD: Caught signal " << caughtSignal << ", server stopped." << std::endl;
        std::raise(caughtSignal);

        // If Python's handler was the one restored, the signal is now pending
        // in Python, so raise it (e.g. as a KeyboardInterrupt) right away.
        if (PyErr_CheckSignals() != 0)
            throw nb::python_error();
    }
}

} // namespace HepEVD_py
