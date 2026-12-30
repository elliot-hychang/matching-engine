#include "me/server.hpp"
#include <cerrno>
#include <system_error>
#include <netinet/in.h>      
#include <sys/socket.h>
#include "me/line_buffer.hpp"
#include "me/protocol.hpp"

namespace me{
    namespace {
        [[noreturn]] void fail(const char* what){   
            throw std::system_error(errno, std::generic_category(), what);
        }
    }

    Socket listenOn(std::uint16_t port){
        Socket listener(socket(AF_INET, SOCK_STREAM, 0));            
        if(listener.get() == -1){ fail("socket"); }              

        int on = 1;                                                  
        if(setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) == -1){ fail("setsockopt"); }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);                               
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);             

        if(bind(listener.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1){ fail("bind"); }
        
        if(listen(listener.get(), SOMAXCONN) == -1){ fail("listen"); }

        return listener;
    }

    void sendText(const Socket& client, const std::string& text){
        if(send(client.get(), text.data(), text.size(), 0) == -1){ fail("send"); }
    }

    Socket acceptClient(const Socket& listener){
        Socket client(accept(listener.get(), nullptr, nullptr));
        if(client.get() == -1){ fail("accept"); }
        return client;
    }

    void handleClient(const Socket& client){
        LineBuffer lines;                            
        char buf[1024];
        while(true){
            const ssize_t n = recv(client.get(), buf, sizeof(buf), 0);
            if(n == -1){ fail("recv"); }
            if(n == 0){ return; }
            lines.append(std::string_view(buf, static_cast<std::size_t>(n)));   // 收到的放進緩衝區

            while(true){                               // 把湊滿的行全部處理完
                if(lines.tooLong()){                      
                    sendText(client, "REJECT line too long\n");
                    return;                            // 不服務了，關閉連線
                }
                const auto line = lines.nextLine();        // 拿一行
                if(!line){ break; }                     // 沒有完整的行了，離開內層迴圈

                const ParseResult result = parseCommand(*line);  
                if(result.command){                     
                    sendText(client, "OK\n");
                }else{
                    sendText(client, "REJECT " + result.error + "\n");  
                }
            }
        }
    }
}