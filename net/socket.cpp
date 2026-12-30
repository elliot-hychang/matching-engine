#include "me/socket.hpp"
#include <unistd.h>                                

namespace me{
    Socket::Socket(int newFd) : fd(newFd) {}        

    Socket::~Socket(){
        if(fd != -1){                             
            close(fd);          
        }
    }

        Socket::Socket(Socket&& other) noexcept : fd(other.fd) {  
        other.fd = -1;                              
    }

    Socket& Socket::operator=(Socket&& other) noexcept {
        if(this != &other){                             
            if(fd != -1){
                close(fd);                                   
            }
            fd = other.fd;                                
            other.fd = -1;
        }
        return *this;
    }

    int Socket::get() const { return fd; }
}
