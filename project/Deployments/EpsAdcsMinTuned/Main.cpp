// ======================================================================
// \title Main.cpp
// \brief Entry point for the Zephyr F' application
// ======================================================================

#include <Os/Os.hpp>
#include <project/Deployments/EpsAdcsMinTuned/Top/EpsAdcsMinTunedTopology.hpp>

int main() {
    Os::init();

    EpsAdcsMinTuned::TopologyState inputs{};
    EpsAdcsMinTuned::setupTopology(inputs);
    EpsAdcsMinTuned::startRateGroups();
    return 0;
}
