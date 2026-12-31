//
// Created by Samien Shrestha on 31/12/2026.
//


#include "../../src/mqrz/kdp/kdpUiController.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

    void require(bool condition, const std::string &message) {
        if (!condition) {
            std::cerr << "FAILED: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void testInitialState() {
        mqrz::kdp::KdpUiController controller;

        require(
            controller.state() == mqrz::kdp::SessionState::Disconnected,
            "Initial controller state is Disconnected"
        );

        require(!controller.isConnected(),
                "Controller initially disconnected");

        require(controller.ports().empty(),
                "Port list initially empty");

        require(controller.console().empty(),
                "Console initially empty");

        require(controller.activeError().empty(),
                "No initial error");
    }

    void testConnectionWithoutSelection() {
        mqrz::kdp::KdpUiController controller;

        require(
            !controller.connectSelected(),
            "Connection rejected without selected port"
        );

        require(
            controller.activeError() == "No serial port selected",
            "Missing selection reports correct error"
        );

        require(!controller.isConnected(),
                "Controller remains disconnected");

        require(controller.console().empty(),
                "No connection attempt logged without selection");
    }

    void testDisconnectedDeployment() {
        mqrz::kdp::KdpUiController controller;

        const std::vector<uint8_t> payload(24, 0x42);

        require(
            !controller.deployAndRun("test.mqb", payload),
            "Deployment rejected while disconnected"
        );

        require(
            !controller.activeError().empty(),
            "Deployment failure exposes an error"
        );

        require(
            controller.state() == mqrz::kdp::SessionState::Disconnected,
            "Deployment failure preserves disconnected state"
        );
    }

    void testStopWhileDisconnected() {
        mqrz::kdp::KdpUiController controller;

        require(
            !controller.requestStop(),
            "STOP rejected while disconnected"
        );

        require(
            !controller.activeError().empty(),
            "STOP failure exposes an error"
        );
    }

    void testConsoleOperations() {
        mqrz::kdp::KdpUiController controller;

        controller.tick();

        require(controller.console().empty(),
                "Tick without connection produces no console entries");

        controller.clearConsole();

        require(controller.console().empty(),
                "Clear console leaves console empty");
    }

    void testErrorResetOnNewOperation() {
        mqrz::kdp::KdpUiController controller;

        require(!controller.connectSelected(),
                "Initial connection attempt fails");

        require(!controller.activeError().empty(),
                "Connection error is available");

        // A new operation clears the previous UI error before
        // asking the session to perform the operation.
        require(
            !controller.requestStop(),
            "STOP still fails while disconnected"
        );

        require(
            !controller.activeError().empty(),
            "New operation reports its own failure"
        );
    }

} // namespace

int main() {
    testInitialState();
    testConnectionWithoutSelection();
    testDisconnectedDeployment();
    testStopWhileDisconnected();
    testConsoleOperations();
    testErrorResetOnNewOperation();

    std::cout << "All KDP UI controller tests passed.\n";
    return EXIT_SUCCESS;
}
