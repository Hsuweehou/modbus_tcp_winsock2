#pragma once
#include <vector>
#include <string>
#include <array>

#ifdef _WIN32
    #pragma comment( lib, "wsock32.lib" )
    #include <winsock2.h>

    #define OS_socket_hndl SOCKET
    #define OS_SOCKET_INVALID INVALID_SOCKET
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <fcntl.h>
    #include <unistd.h>

    #define OS_socket_hndl int
    #define OS_SOCKET_INVALID -1
    #define SD_BOTH SHUT_RDWR
    #define SOCKET_ERROR -1
    #define sscanf_s sscanf
#endif

class Address {
public:
    Address() : address(0), port(0) { }
    Address(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint16_t port) : port(port) {
        address = (a << 24) | (b << 16) | (c << 8) | d;
    }
    Address(uint32_t addr, uint16_t port) : address(addr), port(port) { }
    Address(std::string addr, uint16_t port) : port(port){
        uint8_t a=0, b=0, c=0, d=0;
        sscanf_s(addr.c_str(), "%hhd.%hhd.%hhd.%hhd", &a, &b, &c, &d);
        address = (a << 24) | (b << 16) | (c << 8) | d;
    }
    Address(const Address& A) : address(A.address), port(A.port) { }

    uint32_t GetAddress() const { return address; }
    std::string GetAddressString() const;
    std::wstring GetAddressWString() const;
    uint16_t GetPort() const { return port; }

    bool operator== (Address addr) { return (address == addr.address) && (port == addr.port); }
    bool operator< (const Address& addr) const {
        if (address == addr.address)
            return port < addr.port;
        else
            return address < addr.address;
    }
private:
    uint32_t address;
    uint16_t port;
};

const uint16_t SOCKET_SEND_BUFFER_MAX_SIZE = 65507; // SO_MAX_MSG_SIZE

class Socket {
public:
    Socket();

    ~Socket();

    virtual bool Open(uint16_t port) = 0;

    virtual bool Close();

    virtual bool isOpen() { return socket != OS_SOCKET_INVALID; }

    // 将数据发送到地址 addr
    virtual bool Send(const void* data, size_t size) = 0;

    // 接收数据缓冲区buffer,增加 totalSize
    // 返回TotalSize如果更改，0如果没有新的错误代码为负
	// timeout 仅用于mutex锁模式
    virtual int Receive(uint32_t timeout = 1000) = 0;
    
    // 数据地址
    Address addr = Address();

    // 数据存储缓冲区
    std::array<uint8_t, SOCKET_SEND_BUFFER_MAX_SIZE> buffer;

    //std::vector<uint8_t> buffer;

    // 开始写新数据
    //uint16_t bufOffset = 0; 
    
    // 数据总长度
    // 完全接收时清零
    uint16_t totalSize = 0;

protected:
    // 自动确定何时启动 InitializeSockets
    // socketNum 也被用来确定InitializeSockets 是否正确
    static int socketNum;
	// 阻塞状态
	bool blockMode = false;
    // 套接字，不依赖于TCP/UDP
    OS_socket_hndl socket = OS_SOCKET_INVALID;
};