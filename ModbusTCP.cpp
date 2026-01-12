#include "ModbusTCP.h"
#include <iostream>
#include <array>
#include <thread>

//using namespace std::literals::chrono_literals;//C++11

int ModbusTCP::connectToDevice(Address addr)
{
	D2(std::string("connectToDevice ") + addr.GetAddressString() + ":" +std::to_string(addr.GetPort()) +"\n");
	
	tcpConnect = TCP_Socket::connectTo(addr,true);
	if (!tcpConnect || !tcpConnect->isOpen()) {
		D1(std::string("Connection fault ") + addr.GetAddressString() + ":" +std::to_string(addr.GetPort()) + "\n");
		return -1;
	}

	// 重置请求ID
	lastReqId = 0;

	return 0;
}

// 断开连接（可选）
int ModbusTCP::disconnect() 
{
	//reqMutex.unlock();	
	waitResponse = false; // 以防万一，返回控制

	if (!isConnected())
		return 0;
	
	if (tcpConnect->Close())
		return 0;

	return -1;
}

bool ModbusTCP::readDataReq(const mbFunc func, const uint8_t devAddr, const uint16_t addr, const uint16_t len)
{
	D2(std::string("readDataReq ") + mbFuncToString(func) + " " + std::to_string(addr) + ":" + std::to_string(len) + "\n");

	// 检查函数是否正确选择
	if (func != mbFunc::READ_COILS && func != mbFunc::READ_INPUT_BITS 
		&& func != mbFunc::READ_REGS && func != mbFunc::READ_INPUT_REGS
		&& func != mbFunc::READ_EXTRA_REGS)
	{
		D1(std::string("Read function ") + std::to_string(static_cast<uint8_t>(func)) + " not supported\n");
		return false;
	}

	if (!isConnected()) {
		D1("Error! Connection not possible");
		return false;
	}

	//startWatchDog();
	std::lock_guard<std::mutex> lock(wrMutex);
	while (waitResponse) 
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	reqTime = std::chrono::system_clock::now();
	waitResponse = true;
	auto req = getReq(func, devAddr, addr, len);

	D3("ReadReq", req);

	auto ok = tcpConnect->Send(req.data(), req.size());

	// 如果失败，将立即为下一个请求释放资源。
	if (!ok) {
		//reqMutex.unlock();
		waitResponse = false;
	}

	return ok;
}

bool ModbusTCP::writeDataReq(const mbFunc func, const uint8_t devAddr, const uint16_t addr, /*const uint16_t len,*/ const std::vector<uint16_t> data)
{
	D2(std::string("writeDataReq ") + mbFuncToString(func) + " " + std::to_string(addr) + ":" + std::to_string(data.size()) + "\n");

	if (data.empty() || data.size() >= UINT16_MAX) {
		D1(std::string("writeDataReq error. Incorrect data length"));
		return false;
	}

	if (!tcpConnect) {
		D1("Error! Connection not possible");
		return false;
	}

	//startWatchDog();
	std::lock_guard<std::mutex> lock(wrMutex);
	while (waitResponse)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	reqTime = std::chrono::system_clock::now();
	waitResponse = true;
	std::vector<uint8_t> pack = getReq(func, devAddr, addr, static_cast<uint16_t>(data.size()));

	int limit = 0; // 限制位

	switch (func)
	{
	case ModbusTCP::mbFunc::WRITE_COIL:
		pack.push_back(data[0]?0xFF:0x00);
		pack.push_back(0);
		break;
	case ModbusTCP::mbFunc::WRITE_REG:
		pack.push_back(static_cast<uint8_t>(data[0]>>8));
		pack.push_back(static_cast<uint8_t>(data[0]));
		break;
	case ModbusTCP::mbFunc::WRITE_COILS: {
		limit = COILS_LIMIT;
		int n = 0;
		uint8_t byte = 0;
		for (auto d : data) {
			if (d)
				byte += 1 << n;

			if (--limit == 0)
				break;

			if (++n >= 8) {
				pack.push_back(byte);
				byte = 0;
				n = 0;
			}
		}
		pack.push_back(byte);
		break;
	}
	case ModbusTCP::mbFunc::WRITE_EXTRA_REGS:
		limit = REGS_EX_LIMIT-REGS_LIMIT;
	case ModbusTCP::mbFunc::WRITE_REGS:
		limit += REGS_LIMIT;
		for (auto d : data) {
			pack.push_back(static_cast<uint8_t>(d >> 8));
			pack.push_back(static_cast<uint8_t>(d));
			if (--limit == 0)
				break;
		}
		break;
	default:
		D1(std::string("Write function ") + std::to_string(static_cast<uint8_t>(func)) + " not supported\n");
		return false;
	}

	D3("WriteReq", pack);
	 
	auto ok = tcpConnect->Send(pack.data(), pack.size());

	// 如果失败，将立即为下一个请求释放资源。
	if (!ok) {
		//reqMutex.unlock();
		waitResponse = false;
	}

	return ok;
}

int ModbusTCP::getResponse(mbResponse &response)
{
	// 校验超时
	//if (waitResponse) {
	//	auto curTime = std::chrono::system_clock::now();
	//	if (std::chrono::duration_cast<std::chrono::milliseconds>(curTime - reqTime).count() >= timeout) {
	//		D1("Request timeout\n");
	//		waitResponse = false;
	//		response.errcode = errCode::TIMEOUT;
	//		return 2;
	//	}
	//}
	response = lastReq;
	
	// 接受直到超时或断开连接
	// 当数据包缺失，失败，打印
	while(isConnected()){
		auto dataLen = tcpConnect->Receive(timeout);
		if (dataLen < 0) {
			// 失败则停止等待
			waitResponse = false;
			if (dataLen == -2) {
				D1("Request timeout\n");
				response.errcode = errCode::TIMEOUT;
				return 2;
			}
			else {
				D1(std::string("Data receive error ") + std::to_string(dataLen) + "\n");
				tcpConnect->Close();
				return -1;
			}
		}
		if (dataLen >= 0 && tcpConnect->totalSize>6) {	// 最小buffer大小
			if (tcpConnect->buffer[2] != 0 || tcpConnect->buffer[3] != 0) {
				// 清理缓冲区
				D1(std::string("Receive incorrect packet"));
				tcpConnect->totalSize = 0;
			}

			auto messId = (static_cast<uint16_t>(tcpConnect->buffer[0]) << 8) + static_cast<uint16_t>(tcpConnect->buffer[1]);
			if (messId != lastReqId) {
				// 消息id错误，跳过
				D1(std::string("Message ID is incorrect"));
				tcpConnect->totalSize = 0;
				continue;
			}
			
			uint16_t messLen = (static_cast<uint16_t>(tcpConnect->buffer[4]) << 8) + static_cast<uint16_t>(tcpConnect->buffer[5]);
			if (tcpConnect->totalSize >= (6 + messLen)) // 数据内容
			{ 
				// 下一个请求
				//reqMutex.unlock();

				D3("Receive data", tcpConnect->buffer, 6 + messLen);

				// 在重置waitresponse之前获取响应很重要，否则新请求将替换请求的地址和数据量。
				response = parseResponse();
				if (response.func>mbFunc::UNKNOWN)
					waitResponse = false;

				// 清除缓冲区
				tcpConnect->totalSize = 0;
				return 1;
			}
		}
	}
	return -1;
}

// 检查连接状态
bool ModbusTCP::isConnected() const {
	if (tcpConnect == nullptr)
		return false;
	return tcpConnect->isOpen();
};

std::vector<uint8_t> ModbusTCP::getReq(const mbFunc func, const uint8_t devAddr, const uint16_t addr, uint16_t len)
{
	std::vector<uint8_t> data;

	struct {
		uint16_t id = 0;		//Transaction identifier
		uint16_t zero = 0;		//Protocol Identifier
		uint16_t messLen = 6;	// Message length
		uint8_t devAddr = 0;	// Unit Identifier
		uint8_t fc = 0;			// Function Code
		uint16_t daddr = 0;		// Data Address of the first register
		uint16_t dlen = 0;		// The total number of registers
	} request;

	// 根据寄存器区限制长度
	switch (func)
	{
	case ModbusTCP::mbFunc::WRITE_COILS:
		if (len > COILS_LIMIT)
			len = COILS_LIMIT;
		break;
	case ModbusTCP::mbFunc::WRITE_REGS:
		if (len > REGS_LIMIT)
			len = REGS_LIMIT;
		break;
	case ModbusTCP::mbFunc::WRITE_EXTRA_REGS:
		if (len > REGS_EX_LIMIT)
			len = REGS_EX_LIMIT;
		break;
	default:
		break;
	}

	request.id = htons(getNewReqID());
	request.devAddr = devAddr;
	request.fc = static_cast<uint8_t>(func);
	request.daddr = htons(addr);
	request.dlen = htons(len);

	switch (func)
	{
	case ModbusTCP::mbFunc::WRITE_COIL:
	case ModbusTCP::mbFunc::WRITE_REG:
		//request.messLen += 2; 单寄存器没有长度
		break;
	case ModbusTCP::mbFunc::WRITE_COILS:
		request.messLen += 1/*num of bytes*/ + (len + 7) / 8;
		break;
	case ModbusTCP::mbFunc::WRITE_REGS:
		request.messLen += 1/*num of bytes*/ + len*2;
		break;
	default:
		break;
	}
	auto mesLen = request.messLen;
	request.messLen = htons(mesLen);

	std::copy(reinterpret_cast<uint8_t*>(&request), reinterpret_cast<uint8_t*>(&request) + sizeof(request), std::back_inserter(data));

	if (func == ModbusTCP::mbFunc::WRITE_COIL || func == ModbusTCP::mbFunc::WRITE_REG) {
		// 记录长度
		data.pop_back(); data.pop_back();
	}	

	if (func == ModbusTCP::mbFunc::WRITE_COILS || func == ModbusTCP::mbFunc::WRITE_REGS || func == ModbusTCP::mbFunc::WRITE_EXTRA_REGS)
		data.push_back(static_cast<uint8_t>(mesLen-7));

	// 保存请求内容
	lastReq.device = devAddr;
	lastReq.func = func;
	lastReq.firstElement = addr;
	lastReq.countOfElement = len;
	lastReq.errcode = errCode::NO_ERR;
	lastReq.data.clear();

	return data;
}

ModbusTCP::mbResponse ModbusTCP::parseResponse()
{
	mbResponse response = lastReq;
	auto& resp = tcpConnect->buffer;
	uint16_t messLen = (static_cast<uint16_t>(resp[4]) << 8) + static_cast<uint16_t>(resp[5]);
	response.device = resp[6];
	response.func = static_cast<mbFunc>(resp[7]&0x7F);
	// 检查错误
	if (resp[7] & 0x80) {
		response.errcode = static_cast<errCode>(resp[8]);
	}
	else {
		response.errcode = errCode::NO_ERR;

		auto& data = response.data;
		data.clear();
		auto numOfByte = resp[8];

		switch (response.func)
		{
		case ModbusTCP::mbFunc::READ_COILS:
		case ModbusTCP::mbFunc::READ_INPUT_BITS:
			data.reserve(response.countOfElement);
			for (int i = 0; i < response.countOfElement; i++) {
				data.emplace_back((resp[9+i/8] >> (i % 8)) & 0x1);
			}
			break;
		case ModbusTCP::mbFunc::READ_REGS:
		case ModbusTCP::mbFunc::READ_INPUT_REGS:
			response.countOfElement = numOfByte / 2;
			data.reserve(response.countOfElement);
			for (int i = 0; i < response.countOfElement; i++) {
				uint16_t val = (static_cast<uint16_t>(resp[9 + i*2])<<8) + resp[10 + i*2];
				data.emplace_back(val);
			}
			break;
		case ModbusTCP::mbFunc::READ_EXTRA_REGS:
			response.countOfElement = (messLen - 3) / 2;
			data.reserve(response.countOfElement / 2);
			// 数据复制，转成字节
			for (int i = 0; i < response.countOfElement; i++) {
				uint16_t val = (static_cast<uint16_t>(resp[9 + i*2]) << 8) + resp[10 + i*2];
				data.emplace_back(val);
			}
			break;
		case ModbusTCP::mbFunc::WRITE_COIL:
		case ModbusTCP::mbFunc::WRITE_REG:
		case ModbusTCP::mbFunc::WRITE_COILS:
		case ModbusTCP::mbFunc::WRITE_REGS:
		case ModbusTCP::mbFunc::WRITE_EXTRA_REGS:
			break;
		default:
			response.errcode = errCode::ILLEGAL_FUNCTION;
			D1("receive unknown function");
		}
	}
	return response;
}

//看门狗
//void ModbusTCP::startWatchDog() {
//	reqMutex.lock();
//	reqTime = std::chrono::system_clock::now();
//	std::thread t([&] {
//		auto old_rt = reqTime;

//		while (old_rt == reqTime) {
//			auto curTime = std::chrono::system_clock::now();
//			if (std::chrono::duration_cast<std::chrono::milliseconds>(curTime - reqTime).count() >= timeout) {
//				D1("Request timeout\n");;
//				reqMutex.unlock();
//				break;
//			}
//			std::this_thread::sleep_for(20ms);
//		}
//	});
//	t.detach();
//}

// 错误打印
void ModbusTCP::D1(const std::string text) const
{
	if (debugLevel >= 1)
		std::cout << text;
}

// 事件
void ModbusTCP::D2(const std::string text) const
{
	if (debugLevel >= 2)
		std::cout << text;
}

// 数据容器
template<typename container>
void ModbusTCP::D3(const std::string text, const container& data, size_t realLength) const
{
	if (debugLevel >= 3) {
		size_t sz = realLength ? realLength : data.size();

		std::cout << text << "(" << sz << "): ";
		for (size_t i = 0; i < sz && i < 100; i++) {
			std::cout << std::hex << (int)data[i] << " ";
			if (i == 99)
				std::cout << "...";
		}
		std::cout << std::endl;
	}
}

std::string ModbusTCP::mbFuncToString(mbFunc f)
{
	switch (f)
	{
	case ModbusTCP::mbFunc::READ_COILS:
		return "READ_COILS";
	case ModbusTCP::mbFunc::READ_INPUT_BITS:
		return "READ_INPUT_BITS";
	case ModbusTCP::mbFunc::READ_REGS:
		return "READ_REGS";
	case ModbusTCP::mbFunc::READ_INPUT_REGS:
		return "READ_INPUT_REGS";
	case ModbusTCP::mbFunc::WRITE_COIL:
		return "WRITE_COIL";
	case ModbusTCP::mbFunc::WRITE_REG:
		return "WRITE_REG";
	case ModbusTCP::mbFunc::WRITE_COILS:
		return "WRITE_COILS";
	case ModbusTCP::mbFunc::WRITE_REGS:
		return "WRITE_REGS";
	case ModbusTCP::mbFunc::READ_EXTRA_REGS:
		return "READ_EXTRA_REGS";
	case ModbusTCP::mbFunc::WRITE_EXTRA_REGS:
		return "WRITE_EXTRA_REGS";
	default:
		return "UNKNOWN_FUNCTION";
	}
}

std::string ModbusTCP::mbErrToString(errCode err) {
	switch (err)
	{
	case ModbusTCP::errCode::NO_ERR:
		return "NO_ERR";
		break;
	case ModbusTCP::errCode::ILLEGAL_FUNCTION:
		return "ILLEGAL_FUNCTION";
		break;
	case ModbusTCP::errCode::ADDRESS_NOT_AVALIABLE:
		return "ADDRESS_NOT_AVALIABLE";
		break;
	case ModbusTCP::errCode::ILLEGAL_VALUE:
		return "ILLEGAL_VALUE";
		break;
	case ModbusTCP::errCode::SERVER_FAILURE:
		return "SERVER_FAILURE";
		break;
	case ModbusTCP::errCode::ACKNOWLEDGE:
		return "ACKNOWLEDGE";
		break;
	case ModbusTCP::errCode::SERVER_BUSY:
		return "SERVER_BUSY";
		break;
	case ModbusTCP::errCode::NEGATIVE_ACK:
		return "NEGATIVE_ACK";
		break;
	case ModbusTCP::errCode::MEM_PARITY_PROB:
		return "MEM_PARITY_PROB";
		break;
	case ModbusTCP::errCode::GATEWAY_PROBLEMP:
		return "GATEWAY_PROBLEMP";
		break;
	case ModbusTCP::errCode::GATEWAY_PROBLEMF:
		return "GATEWAY_PROBLEMF";
		break;
	case ModbusTCP::errCode::TIMEOUT:
		return "TIMEOUT";
		break;
	case ModbusTCP::errCode::BAD_DATA:
		return "BAD_DATA";
		break;
	default:
		return "UNKNOWN_ERROR";
		break;
	}
}

bool ModbusTCP::isValidFunc(const int func) {
	switch (func)
	{
	case static_cast<int>(ModbusTCP::mbFunc::READ_COILS):
	case static_cast<int>(ModbusTCP::mbFunc::READ_INPUT_BITS):
	case static_cast<int>(ModbusTCP::mbFunc::READ_REGS):
	case static_cast<int>(ModbusTCP::mbFunc::READ_INPUT_REGS):
	case static_cast<int>(ModbusTCP::mbFunc::WRITE_COIL):
	case static_cast<int>(ModbusTCP::mbFunc::WRITE_REG):
	case static_cast<int>(ModbusTCP::mbFunc::WRITE_COILS):
	case static_cast<int>(ModbusTCP::mbFunc::WRITE_REGS):
	case static_cast<int>(ModbusTCP::mbFunc::READ_EXTRA_REGS):
	case static_cast<int>(ModbusTCP::mbFunc::WRITE_EXTRA_REGS):
		return true;
	default:
		return false;
	}
}