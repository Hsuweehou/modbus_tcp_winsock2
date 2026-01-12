#include "ModbusTCP.h"
#include "iostream"
#include <thread>

// 数据查询请求
/*
**param:设备,读写的寄存器，设备地址，第一个寄存器，数据
*/
bool SendWReq(ModbusTCP& mbDevice, const ModbusTCP::mbFunc func, const uint8_t devaddr, const uint16_t fitstReg, const std::vector<uint16_t> &data) {
	std::cout << "\nSend write request " << ModbusTCP::mbFuncToString(func) << " " << fitstReg << ":" << data.size() << std::endl;
	if (!mbDevice.writeDataReq(func, devaddr, fitstReg, data)) {
		std::cout << "readDataReq return err" << std::endl;
		return false;
	}
	return true;
}
// 读数据请求
bool SendReq(ModbusTCP& mbDevice, const ModbusTCP::mbFunc func, const uint8_t devaddr, const uint16_t firstReg, const uint16_t len) {
	std::cout << "\nSend data request " << ModbusTCP::mbFuncToString(func) << " " << devaddr << ":" << len << std::endl;
	if (!mbDevice.readDataReq(func, devaddr, firstReg, len)) {
		std::cout << "readDataReq return err" << std::endl;
		return false;
	}
	return true;
}
// 接收回复
void ReceiveResponse(ModbusTCP &mbDevice) {
	//std::cout << "Wait response ";
	ModbusTCP::mbResponse resp;
	auto ret = mbDevice.getResponse(resp);
	if (ret>0) {
		std::string data;
		for (auto d : resp.data) {
			data += std::to_string(d);
			data += " ";
		}
		std::cout << std::dec << "Response:"
			<< " dev=" << (int)resp.device
			<< " func=" << static_cast<int>(resp.func) << "(" << ModbusTCP::mbFuncToString(resp.func) << ")"
			<< " errCode=" << static_cast<int>(resp.errcode) << "(" << ModbusTCP::mbErrToString(resp.errcode) << ")"
			<< " firstElement=" << resp.firstElement
			<< " countOfElement=" << resp.countOfElement
			<< "\nData=" << data
			<< std::endl;
		resp.data.clear();
	}
	if (ret < 0) {
		std::cout << "Connection error" << std::endl;
	}
}

int main(int argc, char* argv[]) 
{
	std::string ip = "127.0.0.1";
    int port = 502;
	if (argc > 1){
        ip = argv[1];
    }
		

	auto addr = Address(ip, port);

	ModbusTCP mbDevice;

	// 错误提示：直接打印数据
	mbDevice.debugLevel = 3;

	auto ret = mbDevice.connectToDevice(addr);
	if (ret) {
		std::cout << "connectToDevice return " << ret << std::endl;
		return -1;
	}
	
	// 读取测试
	std::cout << "Type check" << std::endl;
	//站号1、从地址0开始，读10个地址
	if (SendReq(mbDevice, ModbusTCP::mbFunc::READ_COILS, 1, 0, 10))
		ReceiveResponse(mbDevice);

	/*if (SendReq(mbDevice, ModbusTCP::mbFunc::READ_INPUT_BITS, 1, 0, 127))
		ReceiveResponse(mbDevice);
	
	if (SendReq(mbDevice, ModbusTCP::mbFunc::READ_REGS, 1, 0, 123))
		ReceiveResponse(mbDevice);
	
	if (SendReq(mbDevice, ModbusTCP::mbFunc::READ_INPUT_REGS, 1, 0, 123))
		ReceiveResponse(mbDevice);
	*/
	// 写入测试
	std::cout << "Write check" << std::endl;
	std::vector<uint16_t> data = { 1,1,1,1,1,1,1,1,1,1 };
	//for (int i = 0; i < 10; i++)
	//	data.push_back(i);
	//站号1，从地址0写到地址1，写单个地址
	for (int loop = 0; loop < 10; loop++) {
		if (SendWReq(mbDevice, ModbusTCP::mbFunc::WRITE_COIL, 1, loop, data))
			ReceiveResponse(mbDevice);
	}
	data = { 0,1,0,1,0,1,0,1,0,1 };
	//站号1，从地址10写到地址20，写多个地址
	if (SendWReq(mbDevice, ModbusTCP::mbFunc::WRITE_COILS, 1, 10, data))
		ReceiveResponse(mbDevice);

	/*if (SendWReq(mbDevice, ModbusTCP::mbFunc::WRITE_COILS, 10, 1000, data))
		ReceiveResponse(mbDevice);

	if (SendWReq(mbDevice, ModbusTCP::mbFunc::WRITE_REG, 0, 1, data))
		ReceiveResponse(mbDevice);

	if (SendWReq(mbDevice, ModbusTCP::mbFunc::WRITE_REGS, 10, 200, data))
		ReceiveResponse(mbDevice);
	*/
	// 校准速度测试
	std::cout << "Perfomance test (send 10 req READ_COILS)" << std::endl;
	std::cout << "去掉for循环的内部打印才是真实速度" << std::endl;
	auto start = time(nullptr);
	for (int i = 0; i < 10; i++) {
		if (mbDevice.readDataReq(ModbusTCP::mbFunc::READ_COILS, 1, 0, 10)) {
			ModbusTCP::mbResponse resp;
			auto ret = mbDevice.getResponse(resp);
			/*std::string data;
			for (auto d : resp.data) {
				data += std::to_string(d);
				data += " ";
			}
			std::cout << "data: " << data << "\n";*/
		}
	}
	auto end = time(nullptr);
	std::cout << "time=" << end - start << "s, speed ~ " << 127* 10 /(end - start) << " words/s" << std::endl;
	return 0;
}