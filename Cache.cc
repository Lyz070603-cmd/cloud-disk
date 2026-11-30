#include "Cache.h"

#include <workflow/WFTaskFactory.h>

#include "Config.h"

Cache & Cache::instance()
{
    static Cache inst;
    return inst;
}

void Cache::init()
{
    _url = Config::instance().get("redis_url", "redis://127.0.0.1:6379");
    _enabled = Config::instance().getInt("cache_enable", 1) != 0;
    _tokenTtl = Config::instance().getInt("token_ttl", 1800);
    if(_tokenTtl <= 0) {
        _tokenTtl = 1800;
    }
}

std::string Cache::tokenKey(const std::string &token)
{
    return "cloudisk:token:" + token;
}

void Cache::get(const std::string &key, SeriesWork *series, GetCb cb) const
{
    if(!_enabled || series == nullptr) {
        // 缓存关闭/不可用时，让调用方直接回源 MySQL
        cb(false, "");
        return;
    }

    WFRedisTask *task = WFTaskFactory::create_redis_task(_url, 0,
        [cb](WFRedisTask *redisTask) {
            if(redisTask->get_state() != WFT_STATE_SUCCESS) {
                cb(false, "");      // 连接失败/超时 -> 降级
                return;
            }
            protocol::RedisValue value;
            redisTask->get_resp()->get_result(value);
            if(value.is_string()) {
                cb(true, value.string_value());
            } else {
                cb(true, "");       // nil 或其它类型都按未命中处理
            }
        });
    task->get_req()->set_request("GET", {key});
    series->push_back(task);
}

void Cache::setex(const std::string &key, const std::string &value, int ttl,
                  SeriesWork *series, DoneCb cb) const
{
    if(!_enabled || series == nullptr) {
        if(cb) { cb(false); }
        return;
    }

    WFRedisTask *task = WFTaskFactory::create_redis_task(_url, 0,
        [cb](WFRedisTask *redisTask) {
            if(cb) { cb(redisTask->get_state() == WFT_STATE_SUCCESS); }
        });
    task->get_req()->set_request("SETEX", {key, std::to_string(ttl), value});
    series->push_back(task);
}

void Cache::del(const std::string &key, SeriesWork *series, DoneCb cb) const
{
    if(!_enabled || series == nullptr) {
        if(cb) { cb(false); }
        return;
    }

    WFRedisTask *task = WFTaskFactory::create_redis_task(_url, 0,
        [cb](WFRedisTask *redisTask) {
            if(cb) { cb(redisTask->get_state() == WFT_STATE_SUCCESS); }
        });
    task->get_req()->set_request("DEL", {key});
    series->push_back(task);
}