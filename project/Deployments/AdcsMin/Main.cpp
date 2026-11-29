// ======================================================================
// \title Main.cpp
// \brief Entry point for the Zephyr F' application
// ======================================================================

#include <Os/Os.hpp>
#include <project/Deployments/AdcsMin/Top/AdcsMinTopology.hpp>

int main() {
    Os::init();

    AdcsMin::TopologyState inputs{};
    AdcsMin::setupTopology(inputs);
    AdcsMin::startRateGroups();
    return 0;
}
