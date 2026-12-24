#pragma once
#include <string>

namespace rotu {

struct RuntimeInfo {
    const char* game_id;
    const char* expected_sha1;
    const char* status;
};

RuntimeInfo get_runtime_info();
bool is_recomp_module_loaded();

} // namespace rotu
