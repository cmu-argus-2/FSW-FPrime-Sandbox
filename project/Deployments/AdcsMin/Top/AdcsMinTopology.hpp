// ======================================================================
// \title  AdcsMinTopology.hpp
// \brief header file containing the topology instantiation definitions
//
// ======================================================================
#ifndef ADCSMIN_ADCSMINTOPOLOGY_HPP
#define ADCSMIN_ADCSMINTOPOLOGY_HPP

#include <project/Deployments/AdcsMin/Top/AdcsMinTopologyDefs.hpp>

namespace AdcsMin {

//! Initialize, wire, configure and start the topology
void setupTopology(const TopologyState& state);

//! Stop tasks and release resources
void teardownTopology(const TopologyState& state);

//! Run the 1 Hz timer on the calling thread. Does not return.
void startRateGroups();

//! Stop the timer
void stopRateGroups();

}  // namespace AdcsMin
#endif
