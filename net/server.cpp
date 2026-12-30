#include "me/server.hpp"
#include <cerrno>
#include <system_error>
#include <netinet/in.h>      
#include <sys/socket.h>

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

    Socket acceptClient(const Socket& listener){
        Socket client(accept(listener.get(), nullptr, nullptr));
        if(client.get() == -1){ fail("accept"); }
        return client;
    }

    void handleClient(const Socket& client){
        char buf[1024];
        while(true){
            const ssize_t n = recv(client.get(), buf, sizeof(buf), 0);    
            if(n == -1){ fail("recv"); }                        // 出錯
            if(n == 0){ return; }                              // 對方關閉連線
            // 送回去：第三格是「要送幾個 byte」
            if(send(client.get(), buf, static_cast<std::size_t>(n), 0) == -1){ fail("send"); }
        }
    }
}