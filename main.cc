#include "CloudiskServer.h"
#include "Config.h"

#include <cstring>
#include <iostream>

int main(int argc, char *argv[])
{
    // 配置文件路径: 默认 ./config.ini，可用 ./CloudiskServer -c 其它路径.ini 指定
    std::string configPath = "config.ini";
    if(argc >= 3 && (strcmp(argv[1], "-c") == 0 || strcmp(argv[1], "--config") == 0)) {
        configPath = argv[2];
    } else if(argc >= 2) {
        std::cerr << "用法: " << argv[0] << " [-c config.ini]" << std::endl;
        return 1;
    }

    if(!Config::instance().load(configPath)) {
        std::cerr << "读取配置失败, 退出" << std::endl;
        return 1;
    }

    // 必填项缺失时直接退出并提示，避免带着空配置跑起来后到处报错
    std::string mysqlUrl;
    std::string passwordSalt;
    if(!Config::instance().require("mysql_url", mysqlUrl) ||
       !Config::instance().require("password_salt", passwordSalt)) {
        return 1;
    }

    int port = Config::instance().getInt("server_port", 1234);
    if(port <= 0 || port > 65535) {
        std::cerr << "配置项 server_port 不合法: " << port << std::endl;
        return 1;
    }

    std::cout << "配置文件: " << Config::instance().path() << std::endl;

    CloudiskServer cloudiskServer(1);
    cloudiskServer.loadModules();
    cloudiskServer.start(static_cast<unsigned short>(port));
    return 0;
}