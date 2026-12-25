#include "mpc_plugin.h"
#undef MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(C) using MpcVst3PluginClass = C;
#include "LoopShifter.cpp"
#define MPC_VST3_NAME "Loop Shifter"
#define MPC_VST3_VENDOR "ECHOSCAPE"
#define MPC_VST3_URL "https://www.thumpermusic.us"
#define MPC_VST3_VERSION "2.1.0"
#define MPC_VST3_SUBCATEGORIES "Instrument|Synth"
#define MPC_VST3_CID (0x775A40C0, 0x60763226, 0x98024E9B, 0xCF909D81)
#include "mpc_vst3.h"
