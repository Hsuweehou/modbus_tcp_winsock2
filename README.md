# ModBusTCP客户端库。

- 依赖winsock2库，注意winsock2库与Windows库部分定义重合，如发生需要将winsock2.h放在Windows.h前面
- 该库功能类似于libmodbus[(https://github.com/Hsuweehou/libmodbus_cpp)](https://github.com/Hsuweehou/libmodbus_cpp.git)
- Main.cpp列出了各种使用示例。 
- 实现了多线程支持，以防需要从不同的线程发送请求。
- 为了达到最大速度，等待响应阻止请求数据流。

# build
```
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
build with VS 2019
```
# run

- 可以使用modbus slave和modbus poll模拟主从机,运行Main.cpp中的测试用例

```
.\TcpModbusTest.exe
```
