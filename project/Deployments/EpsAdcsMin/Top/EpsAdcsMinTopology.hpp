// ======================================================================
// \title  EpsAdcsMinTopology.hpp
// \brief header file containing the topology instantiation definitions
//
// ======================================================================
#ifndef EPSADCSMIN_EPSADCSMINTOPOLOGY_HPP
#define EPSADCSMIN_EPSADCSMINTOPOLOGY_HPP

#include <project/Deployments/EpsAdcsMin/Top/EpsAdcsMinTopologyDefs.hpp>

namespace EpsAdcsMin {

//! Initialize, wire, configure and start the topology
void setupTopology(const TopologyState& state);

//! Stop tasks and release resources
void teardownTopology(const TopologyState& state);

//! Run the 1 Hz timer on the calling thread. Does not return.
void startRateGroups();

//! Stop the timer
void stopRateGroups();

}  // namespace EpsAdcsMin
#endif
