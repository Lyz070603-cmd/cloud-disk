#ifndef __CLOUDISK_CONFIG_H__
#define __CLOUDISK_CONFIG_H__

#include <map>
#include <string>

// 极简 key = value 配置读取（不引入额外依赖）
// 语法：
//   - 空行忽略
//   - 以 # 或 ; 开头的整行是注释
//   - 空白后跟 # / ; 视为行尾注释（值里直接含 # / ; 不会被截断）
//   - http(s):// 开头的值会自动去掉结尾的 '/'
class Config
{
public:
    static Config & instance();

    // 读取配置文件；失败返回 false 并打印原因
    bool load(const std::string &path);

    // 取字符串；key 不存在或值为空时返回 defaultVal
    std::string get(const std::string &key, const std::string &defaultVal = "") const;

    // 取整数；值非法时返回 defaultVal
    int getInt(const std::string &key, int defaultVal) const;

    // 取必填项；缺失或为空时打印错误并返回 false
    bool require(const std::string &key, std::string &out) const;

    const std::string &path() const { return _path; }

private:
    Config() {}
    std::map<std::string, std::string> _kv;
    std::string _path;
};

#endif