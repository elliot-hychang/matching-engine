#include "me/server.hpp"
#include <cerrno>
#include <csignal>
#include <system_error>
#include <netinet/in.h>      
#include <netinet/tcp.h>
#include <sys/socket.h>
#include "me/line_buffer.hpp"
#include "me/order_handler.hpp"
#include "me/protocol.hpp"
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/signalfd.h>
#include <unordered_map>
#include <utility>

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

    void setNonBlocking(const Socket& s){
        const int flags = fcntl(s.get(), F_GETFL);             
        if(flags == -1){ fail("fcntl"); }
        if(fcntl(s.get(), F_SETFL, flags | O_NONBLOCK) == -1){  
            fail("fcntl");
        }
     }

    void setNoDelay(const Socket& s){
        int on = 1;
        if(setsockopt(s.get(), IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on)) == -1){ fail("setsockopt"); }
    }

    void watch(const Socket& epoll, const Socket& s){           
        epoll_event event{};
        event.events = EPOLLIN;                                 
        event.data.fd = s.get();                                  
        if(epoll_ctl(epoll.get(), EPOLL_CTL_ADD, s.get(), &event) == -1){ fail("epoll_ctl"); }
    }

    struct Client{                                       
        Socket socket;
        LineBuffer lines;
        std::string out;                                 // 待送區：處理好、還沒送的回覆
    };
    using Clients = std::unordered_map<int, Client>;    

    void addClient(const Socket& epoll, const Socket& listener, Clients& clients){
        Socket client = acceptClient(listener);            
        setNonBlocking(client);                           
        setNoDelay(client);
        watch(epoll, client);                               // 幫新客人裝鈴

        const int fd = client.get();                             // 先把號碼記下來
        clients.emplace(fd, Client{std::move(client), LineBuffer{}, ""});   
    }

    bool flush(Client& client){                          // false：連線壞了
        while(!client.out.empty()){                      // 還有東西沒送
            const ssize_t n = send(client.socket.get(), client.out.data(), client.out.size(), MSG_NOSIGNAL);
            if(n == -1){ return errno == EAGAIN; }     
            client.out.erase(0, static_cast<std::size_t>(n));   
        }
        return true;                                    
    }

    void updateWatch(const Socket& epoll, const Client& client){       // 換一種鈴
        epoll_event event{};
        event.events = client.out.empty() ? EPOLLIN : EPOLLOUT;               
        event.data.fd = client.socket.get();
        if(epoll_ctl(epoll.get(), EPOLL_CTL_MOD, event.data.fd, &event) == -1){ fail("epoll_ctl"); }   
    }

    bool handleReadable(Client& client, OrderBook& book, TradeStore& store){                    // false：這個客人要離開
        char buf[1024];
        const ssize_t n = recv(client.socket.get(), buf, sizeof(buf), 0);
        if(n == -1){
            if(errno == EAGAIN){ return true; }    
            return false;                         
        }                       
        if(n == 0){ return false; }                        
        client.lines.append(std::string_view(buf, static_cast<std::size_t>(n)));

        while(true){
            if(client.lines.tooLong()){
                client.out += "REJECT line too long\n";
                flush(client);                              // 請他離開前，盡量把原因送出去
                return false;                           
            }
            const auto line = client.lines.nextLine();         
            if(!line){ return true; }                      

            const ParseResult result = parseCommand(*line);
            if(result.command){
                client.out += handleCommand(*result.command, book, store);      // 真的去下單，回覆放進待送區
            }else{
                client.out += "REJECT " + result.error + "\n";
            }
        }
    }

    Socket makeStopSignal(){                                // 把 Ctrl+C 變成一個 fd
        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, SIGINT);                        // Ctrl+C
        sigaddset(&signals, SIGTERM);                       // kill 指令
        if(sigprocmask(SIG_BLOCK, &signals, nullptr) == -1){ fail("sigprocmask"); }   // 不要直接殺掉程式

        Socket stop(signalfd(-1, &signals, 0));             // 改成從這個 fd 通知我
        if(stop.get() == -1){ fail("signalfd"); }
        return stop;
    }

    void runServer(std::uint16_t port, TradeStore& store){
        Socket listener = listenOn(port);
        setNonBlocking(listener);

        Socket epoll(epoll_create1(0));                      
        if(epoll.get() == -1){ fail("epoll_create1"); }

        watch(epoll, listener);                             // 幫總機裝鈴

        Socket stop = makeStopSignal();
        watch(epoll, stop);                               

        OrderBook book;                                     // 全店共用一本訂單簿
        Clients clients;                                  
        epoll_event events[64];                             
        while(true){
            const int count = epoll_wait(epoll.get(), events, 64, -1);  
            if(count == -1){ fail("epoll_wait"); }

            for(int i = 0; i < count; ++i){                  // 響了幾桌就處理幾桌
                const int fd = events[i].data.fd;         
                if(fd == stop.get()){                           
                    return;                                   // 離開 runServer，解構子會把東西都關好
                }else if(fd == listener.get()){           
                    try{
                        addClient(epoll, listener, clients);
                    }catch(const std::system_error&){
                        // 接這一個失敗，其他客人照常服務
                    }
                }else{
                    Client& client = clients.at(fd);        // 用號碼找到那一桌
                    bool alive = true;
                    if(events[i].events & EPOLLIN){ alive = handleReadable(client, book, store); }   
                    if(alive){ alive = flush(client); }
                    if(alive){ updateWatch(epoll, client); }      
                    else{ clients.erase(fd); }              
                }
            }
        }
    }
}