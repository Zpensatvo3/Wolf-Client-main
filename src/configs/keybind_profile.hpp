#pragma once
#include <string>
namespace configs::keybind_profile {
    std::string capture();
    bool apply(const std::string& payload);
}
