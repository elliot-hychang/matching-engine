#pragma once
#include <optional>
#include <string>
#include <string_view>
#include "me/types.hpp"

namespace me{
    enum class CommandType { Buy, Sell, Cancel }; 

    struct Command{
        CommandType type;
        OrderId id = 0;          
        Price price = 0; 
        Quantity quantity = 0;    
    };

    struct ParseResult{
        std::optional<Command> command;   
        std::string error;          
    };

    ParseResult parseCommand(std::string_view line);
}