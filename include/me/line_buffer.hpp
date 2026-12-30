#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace me{
    class LineBuffer{
    public:
        void append(std::string_view data);      // 把收到的資料接在後面
        std::optional<std::string> nextLine();   // 拿一行，還沒滿一行就沒有
        bool tooLong() const;      
    private:
        std::string buffer; 
        static constexpr std::size_t maxLine = 256;
    };
}