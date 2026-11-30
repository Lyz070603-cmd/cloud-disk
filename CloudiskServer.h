#ifndef __WD_CloudiskServer_HPP__ 
#define __WD_CloudiskServer_HPP__ 

#include <functional>
#include <string>

#include <workflow/WFFacilities.h>
#include <wfrest/HttpServer.h>

class CloudiskServer
{
public:
    CloudiskServer(int cnt) 
    : _waitGroup(cnt)
    {}

    ~CloudiskServer() {}

    void start(unsigned short port);

    void loadModules();

private:
    //模块化的思维方式写代码
    void loadStaticResourceModule();
    void loadUserRegisterModule();
    void loadUserLoginModule();
    void loadUserInfoModule();
    void loadFileQueryModule();
    void loadFileUploadModule();
    void loadFileDownloadModule();

    // 登录态校验：先查 Redis 缓存，未命中再回查 MySQL 并回填缓存。
    // done(true) 表示 token 与 username 匹配；任何异常(Redis/MySQL 失败)都按未登录处理。
    void checkToken(const std::string &username, const std::string &token,
                    SeriesWork *series, std::function<void(bool)> done);

private:
    WFFacilities::WaitGroup _waitGroup;
    wfrest::HttpServer _httpserver;
};

#endif

