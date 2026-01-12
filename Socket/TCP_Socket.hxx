
#pragma once
#include <stdint.h>
#include "Socket.hxx"
#include <thread>
#include <list>
#include <mutex>

class TCP_Socket : public Socket
{
public:

	TCP_Socket();
	TCP_Socket(const Address);
	TCP_Socket(const OS_socket_hndl, const Address);
	~TCP_Socket();

	virtual int Receive(uint32_t timeout = 1000)  final;
	virtual bool Send(const void* data, size_t size) final;


	virtual bool Open(uint16_t port) final;

	static std::recursive_mutex tcpConns_mutex;

	static std::list<TCP_Socket> tcpConnections;

	static TCP_Socket* connectTo(Address, bool blockMode = false);

private:
	std::thread AcceptLoopThread;
};

#define SCAN_TCP_CONNECTIONS(varName) std::lock_guard<std::recursive_mutex> lck(TCP_Socket::tcpConns_mutex); \
	for (auto& varName : TCP_Socket::tcpConnections)
