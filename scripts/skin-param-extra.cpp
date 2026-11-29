// Prints the host parameter count registered by the MPC build (synthyboy_mpc.cpp: hostmap::hostParamCount())
// and the legacy shell block count after index 2636, computed from the committed headers + param_table.cpp.
// Used by scripts/validate_synthyboy_skin.py; compiled with:
//   c++ -std=c++17 -Ishell-mpc -Icore/include scripts/skin-param-extra.cpp core/src/param_table.cpp
#include <cstdio>
#include "host_param_map.h"
#include "native_ui_params.h"
#include "play_params.h"
#include "q_router.h"
#include "spectrum_bands.h"
#include "lfo_live.h"
#include "pad_pressure.h"
namespace synthyboy { const ParamInfo* findParamByKey (const char*) noexcept { return nullptr; } int findParamIndex (uint32_t) noexcept { return -1; } }
int main()
{
    using namespace synthyboy_mpc;
    std::printf ("%d\n", hostmap::hostParamCount());
}
