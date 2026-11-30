// ======================================================================
// \title  EpsAdcsMinTunedTopologyDefs.hpp
// \brief required header file containing the required definitions for the topology autocoder
//
// ======================================================================
#ifndef EPSADCSMINTUNED_EPSADCSMINTUNEDTOPOLOGYDEFS_HPP
#define EPSADCSMINTUNED_EPSADCSMINTUNEDTOPOLOGYDEFS_HPP

// SubtopologyTopologyDefs includes. Base comes first, in a block of its
// own: its defs explain why F Prime headers must precede the Zephyr ones,
// which the others bring in.
#include "project/Subtopologies/Base/SubtopologyTopologyDefs.hpp"

#include "project/Subtopologies/Adcs/SubtopologyTopologyDefs.hpp"
#include "project/Subtopologies/Board/SubtopologyTopologyDefs.hpp"
#include "project/Subtopologies/Eps/SubtopologyTopologyDefs.hpp"

// Telemetry packet list passed to Base.tlmSend in its configComponents phase
#include "project/Deployments/EpsAdcsMinTuned/Top/EpsAdcsMinTuned_EpsAdcsMinTunedPacketsTlmPacketsAc.hpp"

// Definitions are placed within the same namespace as the FPP module that contains the topology.
namespace EpsAdcsMinTuned {

//! This deployment's packet set, under the name Base.tlmSend's phase code uses
namespace TlmPackets = EpsAdcsMinTuned_EpsAdcsMinTunedPacketsTlmPackets;

/**
 * \brief required type definition to carry state
 *
 * The topology autocoder requires a type named `EpsAdcsMinTuned::TopologyState`. None of the instances need any state.
 */
struct TopologyState {};

}  // namespace EpsAdcsMinTuned

#endif
