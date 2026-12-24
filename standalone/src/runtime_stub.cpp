#include "rotu_runtime.h"

namespace rotu {

RuntimeInfo get_runtime_info() {
    return RuntimeInfo{
        "GIQE78",
        "ef1087df2c1f04bf820b975483adf0d0d3f4d8bf",
        "Scaffold ready - waiting for main.dol static recompilation module"
    };
}

bool is_recomp_module_loaded() {
    return false;
}

} // namespace rotu
