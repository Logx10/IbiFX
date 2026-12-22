#include "NativeHost.h"

#include <cstdlib>
#include <iostream>
#include <string>

// Ponte por stdin/stdout: um pedido JSON por linha, uma resposta por linha.
// O protocolo inteiro fica em NativeHost; aqui só há o transporte.
int main(int argc, char** argv)
{
    const std::string flag = argc == 2 ? argv[1] : "";
    if (flag != "--null" && flag != "--duplex" && flag != "--offline")
    {
        std::cerr << "uso: ibifx_native_engine --null | --duplex | --offline\n";
        return 2;
    }
    // IBIFX_RECORDINGS escolhe a pasta das gravações (os testes usam uma
    // temporária); sem ela, recordings/ na pasta atual, como no desktop.
    const char* recordings = std::getenv("IBIFX_RECORDINGS");
    NativeHost host(flag == "--duplex" ? AudioDevice::Mode::Duplex : AudioDevice::Mode::Null, flag == "--offline", {},
                    recordings ? recordings : "recordings");
    std::string line;
    while (std::getline(std::cin, line)) std::cout << host.handleLine(line) << std::endl;
}
