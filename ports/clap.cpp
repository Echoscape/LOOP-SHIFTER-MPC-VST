#include "mpc_plugin.h"
#undef MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(C) using MpcClapPluginClass = C;
#include "LoopShifter.cpp"
#define MPC_CLAP_ID "com.echoscape.loop-shifter"
#define MPC_CLAP_NAME "Loop Shifter"
#define MPC_CLAP_VENDOR "ECHOSCAPE"
#define MPC_CLAP_URL ""
#define MPC_CLAP_VERSION "2.1.0"
#define MPC_CLAP_DESCRIPTION "4-track loop remixer and sequencer: slices loops and re-sequences them with shuffle, reverse, density, pitch, dynamics and ratchets; 12 variations on MIDI notes; per-track filter, crush, delay and reverb."
#define MPC_CLAP_EFFECT_FEATURE CLAP_PLUGIN_FEATURE_MULTI_EFFECTS
#include "mpc_clap.h"
