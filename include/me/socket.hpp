#pragma once

namespace me{
    class Socket{
    public:
        explicit Socket(int newFd);
        ~Socket();                                        

        Socket(const Socket&) = delete;               
        Socket& operator=(const Socket&) = delete;

        Socket(Socket&& other) noexcept;              // 用別人的 fd 建立新的
        Socket& operator=(Socket&& other) noexcept;   // 已經存在，再接收別人的 fd

        int get() const;                            
        private:
        int fd = -1;                             
    };
}
