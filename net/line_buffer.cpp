#include "me/line_buffer.hpp"

namespace me{
    void LineBuffer::append(std::string_view data){
        buffer += data;                                
    }

    std::optional<std::string> LineBuffer::nextLine(){
        const std::size_t end = buffer.find("\n");    
        if(end == std::string::npos){                 
            return std::nullopt;
        }
        std::string line = buffer.substr(0, end);      
        buffer.erase(0, end+1);                          
        return line;
    }
    bool LineBuffer::tooLong() const {
        std::size_t end = buffer.find("\n");   
        if(end == std::string::npos){          
            end = buffer.size();                   
        }
        return end > maxLine;                  
    }
}