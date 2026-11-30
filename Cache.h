#ifndef __CLOUDISK_CACHE_H__
#define __CLOUDISK_CACHE_H__

#include <functional>
#include <string>

#include <workflow/Workflow.h>      // SeriesWork
#include <workflow/RedisMessage.h>  // WFRedisTask

// 极简 Redis 缓存封装（基于 workflow 自带的 Redis 客户端，无需额外依赖）
// 设计原则：缓存只是加速层。Redis 不可用时一律回调 ok=false，
//           由调用方降级去查 MySQL，保证缓存故障不影响服务可用性。
class Cache
{
public:
    // ok 表示这次 Redis 操作是否成功；value 为空字符串表示 key 不存在(未命中)
    using GetCb = std::function<void(bool ok, const std::string &value)>;
    using DoneCb = std::function<void(bool ok)>;

    static Cache & instance();

    // 从配置文件读取 redis_url / cache_enable / token_ttl
    void init();

    bool enabled() const { return _enabled; }
    const std::string &url() const { return _url; }
    int tokenTtl() const { return _tokenTtl; }

    // 异步 GET（任务会 push 到传入的 series 里，和现有 MySQL 任务用法一致）
    void get(const std::string &key, SeriesWork *series, GetCb cb) const;

    // 异步 SETEX
    void setex(const std::string &key, const std::string &value, int ttl,
               SeriesWork *series, DoneCb cb = nullptr) const;

    // 异步 DEL
    void del(const std::string &key, SeriesWork *series, DoneCb cb = nullptr) const;

    // 登录 token 的缓存 key，统一前缀方便 redis-cli 观察
    static std::string tokenKey(const std::string &token);

private:
    Cache() {}
    bool _enabled = false;
    std::string _url = "redis://127.0.0.1:6379";
    int _tokenTtl = 1800;
};

#endif