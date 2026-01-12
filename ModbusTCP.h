#pragma once
#include "Socket/TCP_Socket.hxx"
#include <chrono>
#include <atomic>

// 在Windows上，使用锁定模式，读的速度最快。
// 因为在一个连接中没有异步模式

class ModbusTCP {
public:
	ModbusTCP(unsigned int timeout = 1000) : timeout(timeout) {};
    //数据大小限制
	static const unsigned int COILS_LIMIT = 1968;
	static const unsigned int REGS_LIMIT = 123;
	static const unsigned int REGS_EX_LIMIT = 719;

	enum class mbFunc : uint8_t {
		UNKNOWN = 0,
		READ_COILS = 0x01,
		READ_INPUT_BITS = 0x02,
		READ_REGS = 0x03,
		READ_INPUT_REGS = 0x04,
		WRITE_COIL = 0x05,
		WRITE_REG = 0x06,
		WRITE_COILS = 0x0F,
		WRITE_REGS = 0x10,
		READ_EXTRA_REGS = 67,
		WRITE_EXTRA_REGS = 70,
	};

	enum class errCode : uint8_t {
		NO_ERR = 0,
		ILLEGAL_FUNCTION = 0x01, // Function Code not Supported
		ADDRESS_NOT_AVALIABLE = 0x02,  // Output Address not exists
		ILLEGAL_VALUE = 0x03,    // Output Value not in Range
		SERVER_FAILURE = 0x04,	// Slave Deive Fails to process request
		ACKNOWLEDGE = 0x05,      // Service Need Long Time to Execute
		SERVER_BUSY = 0x06,      // Server Was Unable to Accept MB Request PDU
		NEGATIVE_ACK = 0x07,
		MEM_PARITY_PROB = 0x08,
		GATEWAY_PROBLEMP = 0x0A, // Gateway Path not Available
		GATEWAY_PROBLEMF = 0x0B, // Target Device Failed to Response
		TIMEOUT = 0xFE,
		BAD_DATA = 0XFF,			// Bad Data lenght or Address
	};

	struct mbResponse {
		uint8_t device;
		mbFunc func;
		errCode errcode; 
		uint16_t firstElement;
		uint16_t countOfElement;
		std::vector<uint16_t> data;
	}; //response = { 0 };

	int debugLevel = 0;

	// 建立连接
	int connectToDevice(const Address addr);

	// 断开连接
	int disconnect();

	// 读数据请求
	// 未响应则停止
	bool readDataReq(const mbFunc, const uint8_t devAddr, const uint16_t firstReg, const uint16_t numOfReg);

	// 写数据请求
	// 未响应则停止
	// 长度由数据元素的数量决定，对于线圈，1元素=1线圈。
	bool writeDataReq(const mbFunc, const uint8_t devAddr, const uint16_t addr, const std::vector<uint16_t> data);

	// 接收返回
	// <0 - 通信错误
	// =0 - 无数据
	// >0 - 收到数据
	int getResponse(mbResponse &response);

	// 检查连接
	bool isConnected() const;

	static std::string mbFuncToString(mbFunc);
	static std::string mbErrToString(errCode);

	// 检查函数
	static bool isValidFunc(const int func);
    //设置超时
	void setTimeout(const unsigned int time) { timeout = time; }

private:
	// 套接字
	TCP_Socket *tcpConnect = nullptr;

	// 准备请求
	std::vector<uint8_t> getReq(const mbFunc func, const uint8_t devAddr, const uint16_t addr, uint16_t len);

	// 最后请求数据标志
	uint16_t lastReqId = 0;
	uint16_t getNewReqID() { return ++lastReqId; }
	mbResponse lastReq;

	// 校验返回数据
	mbResponse parseResponse();
	
	// 等待响应时间，ms
	unsigned int timeout;

	// 等待响应数据锁
	//std::mutex reqMutex;
	std::atomic_bool waitResponse{false};
	std::mutex wrMutex;

	// 请求发送时间
	std::chrono::time_point< std::chrono::system_clock> reqTime;

	// 在收到响应之前开始阻止请求
	//void startWatchDog();
	
	// 调试方法
	// 错误消息
	void D1(const std::string) const;
	// 事件报告
	void D2(const std::string) const;
	// 报文内容
	template<typename container>
	void D3(const std::string text, const container& data, size_t realLength = 0) const;
};