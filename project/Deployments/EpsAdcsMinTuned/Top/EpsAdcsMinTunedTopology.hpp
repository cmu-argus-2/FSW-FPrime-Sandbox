// ======================================================================
// \title  EpsAdcsMinTunedTopology.hpp
// \brief header file containing the topology instantiation definitions
//
// ======================================================================
#ifndef EPSADCSMINTUNED_EPSADCSMINTUNEDTOPOLOGY_HPP
#define EPSADCSMINTUNED_EPSADCSMINTUNEDTOPOLOGY_HPP

#include <project/Deployments/EpsAdcsMinTuned/Top/EpsAdcsMinTunedTopologyDefs.hpp>

namespace EpsAdcsMinTuned {

//! Initialize, wire, configure and start the topology
void setupTopology(const TopologyState& state);

//! Stop tasks and release resources
void teardownTopology(const TopologyState& state);

//! Run the 1 Hz timer on the calling thread. Does not return.
void startRateGroups();

//! Stop the timer
void stopRateGroups();

}  // namespace EpsAdcsMinTuned
#endif
