#ifndef ADDP_VERSION_H
#define ADDP_VERSION_H

#include <string_view>

namespace addp {

// Version of the linked library, from the conan recipe
std::string_view version();

} // namespace addp

#endif // ADDP_VERSION_H
