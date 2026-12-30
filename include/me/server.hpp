#pragma once
#include <cstdint>
#include "me/socket.hpp"

namespace me{
    Socket listenOn(std::uint16_t port);
    Socket acceptClient(const Socket& listener);
    void handleClient(const Socket& client);
}

