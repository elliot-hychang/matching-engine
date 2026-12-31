#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/socket.h>

#include <type_traits>
#include <utility>

#include "me/socket.hpp"

using me::Socket;

namespace {

int openFd() { return ::socket(AF_INET, SOCK_STREAM, 0); }

bool isOpen(int fd) { return ::fcntl(fd, F_GETFD) != -1; }

}  // namespace

static_assert(!std::is_copy_constructible_v<Socket>);
static_assert(!std::is_copy_assignable_v<Socket>);
static_assert(std::is_nothrow_move_constructible_v<Socket>);
static_assert(std::is_nothrow_move_assignable_v<Socket>);

TEST(Socket, ClosesOnDestruction) {
    const int fd = openFd();
    {
        const Socket s(fd);
        EXPECT_EQ(s.get(), fd);
        EXPECT_TRUE(isOpen(fd));
    }
    EXPECT_FALSE(isOpen(fd));
}

TEST(Socket, MoveConstructorTransfersOwnership) {
    const int fd = openFd();
    Socket destination(-1);
    {
        Socket source(fd);
        Socket moved(std::move(source));
        EXPECT_EQ(source.get(), -1);
        EXPECT_EQ(moved.get(), fd);
        destination = std::move(moved);
    }
    EXPECT_TRUE(isOpen(fd));  // the moved-from sockets must not close it
    EXPECT_EQ(destination.get(), fd);
}

TEST(Socket, MoveAssignmentClosesTheOldFd) {
    const int oldFd = openFd();
    const int newFd = openFd();
    Socket target(oldFd);
    Socket source(newFd);
    target = std::move(source);
    EXPECT_FALSE(isOpen(oldFd));
    EXPECT_TRUE(isOpen(newFd));
    EXPECT_EQ(target.get(), newFd);
    EXPECT_EQ(source.get(), -1);
}

TEST(Socket, SelfMoveKeepsTheFd) {
    const int fd = openFd();
    Socket s(fd);
    Socket& alias = s;
    s = std::move(alias);
    EXPECT_EQ(s.get(), fd);
    EXPECT_TRUE(isOpen(fd));
}
