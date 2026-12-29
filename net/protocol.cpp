#include "me/protocol.hpp"
#include <vector>
#include <charconv>
#include <system_error>

namespace me{
    namespace {
        std::vector<std::string_view> split(std::string_view line){
            std::vector<std::string_view> words;
            std::size_t pos = 0;                      
            while(pos < line.size()){
                std::size_t end = line.find(" ", pos);   
                if(end == std::string_view::npos){       
                    end = line.size();                          
                }
                if(end > pos){                            
                    words.push_back(line.substr(pos, end-pos));   
                }
                pos = end+1;                               
            }
            return words;
        }

        std::optional<std::int64_t> toNumber(std::string_view word){
            std::int64_t value = 0;
            const char* first = word.data();              
            const char* last = word.data() + word.size();            
            auto result = std::from_chars(first, last, value);

            if(result.ec != std::errc{}){                   
                return std::nullopt;
            }
            if(result.ptr != last){                 
                return std::nullopt;
            }
            return value;                                    
        }
    }

    ParseResult parseCommand(std::string_view line){
        const auto words = split(line);
        if(words.empty()){
            return {std::nullopt, "empty command"};     
        }

        if(words[0] == "CANCEL"){
            if(words.size() != 2){                  
                return {std::nullopt, "wrong number of fields"};
            }
            const auto id = toNumber(words[1]);
            if(!id){
                return {std::nullopt, "invalid number"};
            }
            return {Command{CommandType::Cancel, *id}, ""};   
        }

        if(words[0] == "BUY" || words[0] == "SELL"){
            if(words.size() != 4){
                return {std::nullopt, "wrong number of fields"};
            }
            const auto id = toNumber(words[1]);
            const auto price = toNumber(words[2]);
            const auto quantity = toNumber(words[3]);
            if(!id || !price || !quantity ){                
                return {std::nullopt, "invalid number"};
            }
            if(*price <= 0 || *quantity<=0){
                return {std::nullopt, "price and quantity must be positive"};
            }
                        const CommandType type = words[0] == "BUY" ? CommandType::Buy : CommandType::Sell;
            return {Command{type, *id, *price, *quantity}, ""};
        }

        return {std::nullopt, "unknown command"};
    }
}