// Standalone Windows launcher. No code, addresses or room settings are written to disk.
#include "../../src/platform/native/coop_link.h"
#include <iphlpapi.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int Error(const char* text)
{
    std::cerr << "\n" << text << "\nPressione Enter para sair.";
    std::string wait;
    std::getline(std::cin,wait);
    return 1;
}

void Addresses()
{
    ULONG size = 0;
    if (GetAdaptersAddresses(AF_INET,0,nullptr,nullptr,&size) != ERROR_BUFFER_OVERFLOW) return;
    std::vector<unsigned char> data(size);
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
    if (GetAdaptersAddresses(AF_INET,0,nullptr,list,&size)) return;
    std::cout << "\nSeus enderecos locais ou de VPN (informe o da rede em comum):\n";
    for (auto* a = list; a; a = a->Next)
    {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next)
        {
            auto* addr = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
            char text[INET_ADDRSTRLEN];
            if (addr && addr->sin_family == AF_INET && Coop::PrivateAddress(ntohl(addr->sin_addr.s_addr)) &&
                inet_ntop(AF_INET,&addr->sin_addr,text,sizeof text))
                std::cout << "  " << text << "\n";
        }
    }
}

int main()
{
    wchar_t file[32768];
    if (!GetModuleFileNameW(nullptr,file,32768)) return Error("Pasta indisponivel.");
    fs::path folder = fs::path(file).parent_path();
    fs::path exe = folder / "CrashTwinsanity.exe";
    if (!fs::exists(exe) || !fs::exists(folder/"portable.txt"))
        return Error("Extraia a pasta CoopOnline completa antes de iniciar.");
    std::error_code ec;
    fs::create_directories(folder/"User",ec);
    if (ec) return Error("Sem permissao para criar a pasta User do coop.");
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2,2),&data)) return Error("Falha ao iniciar a rede.");
    std::cout << "\n  CRASH TWINSANITY    /    COOP ONLINE    /    TESTE 01\n"
              << "\n  Dois PCs na mesma rede ou VPN privada. Usem a mesma versao.\n"
              << "  Cada jogador usa seu disco PAL. Saves independentes.\n";
    Addresses();
    std::cout << "\n[1] Criar sala    [2] Entrar em sala\nEscolha: ";
    std::string role, peer, code;
    if (!std::getline(std::cin,role) || (role!="1" && role!="2")) return Error("Opcao invalida.");
    if (role=="1")
    {
        unsigned char bytes[16];
        if (BCryptGenRandom(nullptr,bytes,sizeof bytes,BCRYPT_USE_SYSTEM_PREFERRED_RNG))
            return Error("Nao foi possivel criar a sala.");
        const char* digits = "0123456789abcdef";
        for (unsigned char b : bytes)
        {
            code += digits[b>>4];
            code += digits[b&15];
        }
        std::cout << "\nEnvie este codigo em privado ao parceiro:\n" << code << "\n";
    }
    else
    {
        std::cout << "Cole o codigo da sala: ";
        std::getline(std::cin,code);
        if (code.size()!=32 || code.find_first_not_of("0123456789abcdef")!=std::string::npos)
            return Error("Codigo invalido. Copie os 32 caracteres.");
    }
    std::cout << "\nDigite o IPv4 do OUTRO jogador na rede em comum: ";
    std::getline(std::cin,peer);
    in_addr addr{};
    if (peer.find('\0')!=std::string::npos || inet_pton(AF_INET,peer.c_str(),&addr)!=1 ||
        !Coop::PrivateAddress(ntohl(addr.s_addr)))
        return Error("Use o IPv4 da rede local ou da VPN privada.");
    WSACleanup();
    if (!SetEnvironmentVariableA("CTCOOP_PEER",peer.c_str()) || !SetEnvironmentVariableA("CTCOOP_ROOM",code.c_str()))
        return Error("Nao foi possivel preparar a sala.");
    if (role=="2") SetEnvironmentVariableA("CTCOOP_GUEST","1");
    else SetEnvironmentVariableA("CTCOOP_GUEST",nullptr);
    STARTUPINFOW startup{};
    startup.cb=sizeof startup;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(),nullptr,nullptr,nullptr,FALSE,DETACHED_PROCESS,nullptr,folder.c_str(),&startup,&process))
        return Error("Nao foi possivel iniciar o jogo.");
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}
