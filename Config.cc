#include "Config.h"

#include <cstdlib>
#include <fstream>
#include <iostream>

Config & Config::instance()
{
    static Config inst;
    return inst;
}

static std::string trim(const std::string &s)
{
    const char *ws = " \t\r\n";
    std::string::size_type begin = s.find_first_not_of(ws);
    if(begin == std::string::npos) {
        return "";
    }
    std::string::size_type end = s.find_last_not_of(ws);
    return s.substr(begin, end - begin + 1);
}

bool Config::load(const std::string &path)
{
    std::ifstream in(path.c_str());
    if(!in) {
        std::cerr << "无法打开配置文件: " << path << std::endl;
        return false;
    }

    _kv.clear();
    _path = path;
    std::string line;
    int lineNo = 0;
    while(std::getline(in, line)) {
        ++lineNo;

        // 去掉 Windows/某些编辑器产生的 UTF-8 BOM
        if(lineNo == 1 && line.size() >= 3 &&
           static_cast<unsigned char>(line[0]) == 0xEF &&
           static_cast<unsigned char>(line[1]) == 0xBB &&
           static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        // 行首注释
        std::string::size_type first = line.find_first_not_of(" \t");
        if(first != std::string::npos && (line[first] == '#' || line[first] == ';')) {
            continue;
        }

        // 行尾注释：只处理"空白 + #/;"，避免把值里的 # / ; 截断
        std::string::size_type p = line.find_first_of("#;");
        while(p != std::string::npos) {
            std::string::size_type q = p;
            while(q > 0 && (line[q - 1] == ' ' || line[q - 1] == '\t')) {
                --q;
            }
            if(q != p) {// # 前面是空白 -> 从这里开始都是注释
                line.erase(q);
                break;
            }
            p = line.find_first_of("#;", p + 1);
        }

        std::string text = trim(line);
        if(text.empty()) {
            continue;
        }

        std::string::size_type eq = text.find('=');
        if(eq == std::string::npos) {
            std::cerr << path << ":" << lineNo << ": 忽略无法解析的行: " << text << std::endl;
            continue;
        }

        std::string key = trim(text.substr(0, eq));
        std::string value = trim(text.substr(eq + 1));
        if(key.empty()) {
            std::cerr << path << ":" << lineNo << ": 忽略 key 为空的行" << std::endl;
            continue;
        }

        // http(s):// 地址统一去掉结尾的 '/'，方便后续拼接
        if(value.compare(0, 7, "http://") == 0 || value.compare(0, 8, "https://") == 0) {
            while(!value.empty() && value[value.size() - 1] == '/') {
                value.erase(value.size() - 1);
            }
        }

        _kv[key] = value;
    }

    return true;
}

std::string Config::get(const std::string &key, const std::string &defaultVal) const
{
    std::map<std::string, std::string>::const_iterator it = _kv.find(key);
    if(it == _kv.end() || it->second.empty()) {
        return defaultVal;
    }
    return it->second;
}

int Config::getInt(const std::string &key, int defaultVal) const
{
    std::string value = get(key);
    if(value.empty()) {
        return defaultVal;
    }

    char *end = NULL;
    long number = strtol(value.c_str(), &end, 10);
    if(end == value.c_str() || *end != '\0') {
        std::cerr << "配置项 " << key << " 不是合法整数: " << value << std::endl;
        return defaultVal;
    }
    return static_cast<int>(number);
}

bool Config::require(const std::string &key, std::string &out) const
{
    out = get(key);
    if(out.empty()) {
        std::cerr << "配置缺少必填项: " << key << " (配置文件: " << _path << ")" << std::endl;
        return false;
    }
    return true;
}