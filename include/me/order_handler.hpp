#pragma once
#include <string>
#include "me/order_book.hpp"
#include "me/protocol.hpp"

namespace me{
    std::string handleCommand(const Command& command, OrderBook& book);   // 執行指令，回傳要給客人的回覆
}
