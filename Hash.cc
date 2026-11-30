#include "Hash.h"
#include "unixHeader.h"

#include <openssl/sha.h>
#include <iostream>
using std::cout;
using std::endl;
using std::string;



std::string Hash::sha1() const
{
    int fd = open(_filename.c_str(), O_RDONLY);
    cout << "_filename:" << _filename << endl;
    if(fd < 0) {
        perror("open");
        return string();
    }
    char buff[1024] = {0};
    SHA_CTX ctx;
    SHA1_Init(&ctx);

    while(1) {
        ssize_t ret = read(fd, buff, 1024);
        if(ret <= 0) {//0表示读完; <0表示读失败, 不能把-1当作长度继续计算
            break;
        }
        SHA1_Update(&ctx, buff, ret);
        bzero(buff, sizeof(buff));
    }
    close(fd);//必须关闭fd, 否则每次上传都会泄漏一个文件描述符
    unsigned char md[20] = {0};
    SHA1_Final(md, &ctx);
    char fragment[3] = {0};
    string result;
    for(int i = 0; i < 20; ++i) {
        sprintf(fragment, "%02x", md[i]);
        result += fragment;
    }
    return result;
}
