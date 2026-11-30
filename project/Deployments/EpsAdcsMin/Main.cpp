// ======================================================================
// \title Main.cpp
// \brief Entry point for the Zephyr F' application
// ======================================================================

#include <Os/Os.hpp>
#include <project/Deployments/EpsAdcsMin/Top/EpsAdcsMinTopology.hpp>

int main() {
    Os::init();

    EpsAdcsMin::TopologyState inputs{};
    EpsAdcsMin::setupTopology(inputs);
    EpsAdcsMin::startRateGroups();
    return 0;
}
