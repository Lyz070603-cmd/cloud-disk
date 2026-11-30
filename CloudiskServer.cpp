#include "CloudiskServer.h"
#include "Config.h"
#include "Cache.h"
#include "Token.h"
#include "Hash.h"
#include "unixHeader.h"

#include <workflow/MySQLMessage.h>
#include <workflow/MySQLResult.h>
#include <wfrest/Json.h>
#include <nlohmann/json.hpp>

#include <iostream>
#include <ctime>

using namespace wfrest;
using std::string;
using std::cout;
using std::endl;
using std::vector;

void CloudiskServer::start(unsigned short port)
{
    if(_httpserver.track().start(port) == 0) {
        _httpserver.list_routes();
        _waitGroup.wait();
        _httpserver.stop();
    } else {
        printf("Cloudisk Server Start Failed!\n");
    }
}

void CloudiskServer::loadModules()
{
    loadStaticResourceModule();
    loadUserRegisterModule();
    loadUserLoginModule();
    loadUserInfoModule();
    loadFileQueryModule();
    loadFileUploadModule();
    loadFileDownloadModule();
}

// 从 token 末尾 14 位(genToken 生成的时间戳)解析出签发时间。
// 用于 Redis 缓存未命中/被清空时，依然能判断 token 是否已超过有效期，
// 避免“缓存过期后又回源 MySQL 把 token 重新救活”导致会话永不过期。
static time_t tokenIssueTime(const string &token)
{
    if(token.size() < 14) {
        return 0;
    }
    string ts = token.substr(token.size() - 14);
    struct tm tmValue = {};
    if(strptime(ts.c_str(), "%Y%m%d%H%M%S", &tmValue) == nullptr) {
        return 0;
    }
    return mktime(&tmValue);   // genToken 用的是 localtime，这里保持一致
}

// 登录态校验：先查 Redis，未命中再回查 MySQL 并回填 Redis。
// Redis 出错/未配置时自动降级到 MySQL；两边都没有(或 token 已过期)则视为未登录。
void CloudiskServer::checkToken(const string &username, const string &token,
                                SeriesWork *series, std::function<void(bool)> done)
{
    if(username.empty() || token.empty()) {
        done(false);
        return;
    }

    Cache::instance().get(Cache::tokenKey(token), series, [=](bool ok, const string &cachedUser) {
        if(ok && !cachedUser.empty()) {
            // 缓存命中：直接比对用户名
            done(cachedUser == username);
            return;
        }

        // 缓存未命中(或 Redis 不可用) -> 回查 MySQL
        string mysqlurl(Config::instance().get("mysql_url"));
        auto *mysqlTask = WFTaskFactory::create_mysql_task(mysqlurl, 1,
            [=](WFMySQLTask *mysqltask) {
                if(mysqltask->get_state() != WFT_STATE_SUCCESS) {
                    done(false);
                    return;
                }
                auto *mysqlResp = mysqltask->get_resp();
                if(mysqlResp->get_packet_type() == MYSQL_PACKET_ERROR) {
                    done(false);
                    return;
                }
                using namespace protocol;
                MySQLResultCursor cursor(mysqlResp);
                bool found = false;
                if(cursor.get_cursor_status() == MYSQL_STATUS_GET_RESULT) {
                    vector<vector<MySQLCell>> matrix;
                    cursor.fetch_all(matrix);
                    found = !matrix.empty() && !matrix[0].empty();
                }

                // 数据库里有记录，还要确认 token 没超过有效期(和 Redis TTL 一致)
                bool expired = false;
                if(found) {
                    time_t issued = tokenIssueTime(token);
                    time_t now = time(nullptr);
                    expired = (issued <= 0) ||
                              (now - issued > static_cast<time_t>(Cache::instance().tokenTtl()));
                }

                if(found && !expired) {
                    // 回填缓存，后续请求直接命中；回填失败不影响本次结果
                    Cache::instance().setex(Cache::tokenKey(token), username,
                                            Cache::instance().tokenTtl(), series);
                    done(true);
                } else {
                    done(false);
                }
            });

        string sql("select user_name from cloudisk.tbl_user_token where user_name = '");
        sql += username + "' and user_token = '" + token + "' limit 1";
        mysqlTask->get_req()->set_query(sql);
        series->push_back(mysqlTask);
    });
}


void CloudiskServer::loadStaticResourceModule()
{
    _httpserver.GET("/user/signup", [](const HttpReq *, HttpResp * resp){
        resp->File("static/view/signup.html");
    });

    _httpserver.GET("/static/view/signin.html", [](const HttpReq *, HttpResp * resp){
        resp->File("static/view/signin.html");
    });
    
    _httpserver.GET("/static/view/home.html", [](const HttpReq *, HttpResp * resp){
        resp->File("static/view/home.html");
    });

    _httpserver.GET("/static/js/auth.js", [](const HttpReq *, HttpResp * resp){
        resp->File("static/js/auth.js");
    });

    _httpserver.GET("/static/img/avatar.jpeg", [](const HttpReq *, HttpResp * resp){
        resp->File("static/img/avatar.jpeg");
    });

    _httpserver.GET("/file/upload", [](const HttpReq *, HttpResp * resp){
        resp->File("static/view/index.html");
    });
    _httpserver.Static("/file/upload_files","static/view/upload_files");
}
void CloudiskServer::loadUserRegisterModule()
{
    _httpserver.POST("/user/signup", [](const HttpReq *req, HttpResp * resp, SeriesWork * series){
        if(req->content_type() == APPLICATION_URLENCODED) {
            //1. 解析请求, 获取用户名和密码
            auto formKV = req->form_kv();
            string username = formKV["username"];
            string password = formKV["password"];
            cout << "username:" << username << endl;
            cout << "password:" << password << endl;
            if(username.empty() || password.empty()) {
                //用户名或密码为空, 不写库, 直接返回失败
                resp->String("Signup Failed");
                return;
            }
            //2. 对密码进行加密
            string salt(Config::instance().get("password_salt"));//盐从配置文件读取, 注册/登录必须一致
            string encodedPassword(crypt(password.c_str(), salt.c_str()));
            cout << "mi wen:" << encodedPassword << endl;
            //将用户信息存储到数据库MySQL中
            string mysqlurl(Config::instance().get("mysql_url"));
            auto mysqlTask = WFTaskFactory::create_mysql_task(mysqlurl, 1, 
            [resp](WFMySQLTask * mysqltask){
                //0. 对任务的状态进行检测
                int state = mysqltask->get_state();
                int error = mysqltask->get_error();
                if(state != WFT_STATE_SUCCESS) {
                    printf("%s\n", WFGlobal::get_error_string(state, error));
                    resp->String("Signup Failed");
                    return;
                }
                //1. 检测SQL语句是否存在语法错误
                auto mysqlResp = mysqltask->get_resp();
                if(mysqlResp->get_packet_type() == MYSQL_PACKET_ERROR) {
                    printf("ERROR %d: %s\n", mysqlResp->get_error_code(),
                           mysqlResp->get_error_msg().c_str());
                    resp->String("Signup Failed");
                    return;
                }
                using namespace protocol;
                MySQLResultCursor cursor(mysqlResp);
                if(cursor.get_cursor_status() == MYSQL_STATUS_OK) {
                    //2. 成功写入数据库了
                    printf("Query OK. %llu row affected.\n",cursor.get_affected_rows());
                    resp->String("SUCCESS");   
                } else {
                    resp->String("Signup Failed");
                }
            });
            string sql("INSERT INTO cloudisk.tbl_user(user_name, user_pwd) VALUES('");
            sql += username + "', '" + encodedPassword + "')";
            cout << "sql:\n" << sql << endl;
            mysqlTask->get_req()->set_query(sql);
            series->push_back(mysqlTask);
        } else {
            //只支持表单提交; 其他 Content-Type 也要返回响应, 否则请求会一直挂起
            resp->String("Signup Failed");
        }
    });
}

void CloudiskServer::loadUserLoginModule()
{
    _httpserver.POST("/user/signin", [](const HttpReq *req, HttpResp * resp, SeriesWork * series){
        if(req->content_type() == APPLICATION_URLENCODED) {
            //1. 解析请求, 获取用户名和密码
            auto formKV = req->form_kv();
            string username = formKV["username"];
            string password = formKV["password"];
            cout << "username:" << username << endl;
            cout << "password:" << password << endl;
            if(username.empty() || password.empty()) {
                //用户名或密码为空, 不查库, 直接返回失败
                resp->String("Signin Failed");
                return;
            }
            //2. 对密码进行加密
            string salt(Config::instance().get("password_salt"));//盐从配置文件读取, 注册/登录必须一致
            string encodedPassword(crypt(password.c_str(), salt.c_str()));
            cout << "mi wen:" << encodedPassword << endl;
            //3. 从数据库MySQL中读取用户信息进行登录验证
            string mysqlurl(Config::instance().get("mysql_url"));
            auto mysqlTask = WFTaskFactory::create_mysql_task(mysqlurl, 1, 
            [=](WFMySQLTask * mysqltask){
                //0. 对任务的状态进行检测
                int state = mysqltask->get_state();
                int error = mysqltask->get_error();
                if(state != WFT_STATE_SUCCESS) {
                    printf("%s\n", WFGlobal::get_error_string(state, error));
                    resp->String("Signin Failed");
                    return;
                }
                //1. 检测SQL语句是否存在语法错误
                auto mysqlResp = mysqltask->get_resp();
                if(mysqlResp->get_packet_type() == MYSQL_PACKET_ERROR) {
                    printf("ERROR %d: %s\n", mysqlResp->get_error_code(),
                           mysqlResp->get_error_msg().c_str());
                    resp->String("Signin Failed");
                    return;
                }
                using namespace protocol;
                MySQLResultCursor cursor(mysqlResp);
                if(cursor.get_cursor_status() == MYSQL_STATUS_OK) {
                    //2. 成功写入数据库了
                    printf("Query OK. %llu row affected.\n",cursor.get_affected_rows());
                    resp->String("Login Failed");   
                } else if(cursor.get_cursor_status() == MYSQL_STATUS_GET_RESULT){
                    //3. 读取数据
                    vector<vector<MySQLCell>> matrix;
                    cursor.fetch_all(matrix);
                    if(matrix.empty() || matrix[0].empty()) {
                        //用户不存在时查询结果为空, 不能直接访问matrix[0][0]
                        resp->String("Signin Failed");
                        return;
                    }
                    string M = matrix[0][0].as_string();
                    cout << "M:" << M << endl;
                    if(encodedPassword == M) {
                        //3.1登录成功的情况, 生成Token信息
                        Token token(username, salt);
                        string tokenStr = token.genToken();
                        //3.2构造一个JSON对象，发送给客户端
                        using Json = nlohmann::json;
                        Json msg;
                        Json data;
                        data["Token"] = tokenStr;
                        data["Username"] = username;
                        data["Location"] = "/static/view/home.html";//跳转到用户中心页面
                        msg["data"] = data;
                        resp->String(msg.dump());//序列化之后，发送给客户端

                        //3.3 将Token保存到数据库中
                        auto nextTask = WFTaskFactory::create_mysql_task(mysqlurl, 1, nullptr);
                        string sql("REPLACE INTO cloudisk.tbl_user_token(user_name, user_token)VALUES('");
                        sql += username + "', '" + tokenStr + "')";
                        nextTask->get_req()->set_query(sql);
                        series->push_back(nextTask);

                        //3.4 双写：把 token 写入 Redis 缓存(带过期时间)，后续请求先查缓存
                        Cache::instance().setex(Cache::tokenKey(tokenStr), username,
                                                Cache::instance().tokenTtl(), series);
                        
                    } else {
                        //登录失败的情况
                        resp->String("Login Failed");
                    }
                } else {
                    //SQL执行异常等情况: 也必须返回响应, 否则请求会一直挂起
                    resp->String("Signin Failed");
                }
            });
            string sql("select user_pwd from cloudisk.tbl_user where user_name = '");
            sql += username + "' limit 1";
            cout << "sql:\n" << sql << endl;
            mysqlTask->get_req()->set_query(sql);
            series->push_back(mysqlTask);
        } else {
            //只支持表单提交; 其他 Content-Type 也要返回响应, 否则请求会一直挂起
            resp->String("Signin Failed");
        }
    });
}

void CloudiskServer::loadUserInfoModule()
{
    _httpserver.GET("/user/info", [this](const HttpReq *req, HttpResp * resp, SeriesWork * series){
        //1. 解析请求
        string username = req->query("username");
        string tokenStr = req->query("token");
        cout << "username:" << username << endl;
        cout << "token:" << tokenStr << endl;

        //2. 校验登录态(先 Redis，未命中回查 MySQL)
        checkToken(username, tokenStr, series, [=](bool authed){
            if(!authed) {
                resp->set_status(401);
                resp->String("Not Login");
                return;
            }

            string mysqlurl(Config::instance().get("mysql_url"));
            auto mysqlTask = WFTaskFactory::create_mysql_task(mysqlurl, 1, 
            [=](WFMySQLTask * mysqltask){
                //0. 对任务的状态进行检测
                int state = mysqltask->get_state();
                int error = mysqltask->get_error();
                if(state != WFT_STATE_SUCCESS) {
                    printf("%s\n", WFGlobal::get_error_string(state, error));
                    resp->String("error");
                    return;
                }
                //1. 检测SQL语句是否存在语法错误
                auto mysqlResp = mysqltask->get_resp();
                if(mysqlResp->get_packet_type() == MYSQL_PACKET_ERROR) {
                    printf("ERROR %d: %s\n", mysqlResp->get_error_code(),
                           mysqlResp->get_error_msg().c_str());
                    resp->String("error");
                    return;
                }
                using namespace protocol;
                MySQLResultCursor cursor(mysqlResp);
                if(cursor.get_cursor_status() == MYSQL_STATUS_GET_RESULT) {
                    //读操作,获取用户的注册时间
                    vector<vector<MySQLCell>> matrix;
                    cursor.fetch_all(matrix);
                    if(matrix.empty() || matrix[0].empty()) {
                        //用户不存在, 查询结果为空
                        resp->String("error");
                        return;
                    }
                    string signupAt = matrix[0][0].as_string();
                    using Json = nlohmann::json;
                    Json msg;
                    Json data;
                    data["Username"] = username;
                    data["SignupAt"] = signupAt;
                    msg["data"] = data;
                    resp->String(msg.dump());
                } else {
                    //没有读取到正确的信息
                    resp->String("error");
                }
            });
            string sql("select signup_at from cloudisk.tbl_user where user_name = '");
            sql += username + "'";
            mysqlTask->get_req()->set_query(sql);
            series->push_back(mysqlTask);
        });
    });    
}

void CloudiskServer::loadFileQueryModule()
{
    _httpserver.POST("/file/query", [this](const HttpReq *req, HttpResp * resp, SeriesWork * series){
        //1. 解析请求: 查询词
        string username = req->query("username");
        string tokenStr = req->query("token");
        cout << "username:" << username << endl;
        cout << "token:" << tokenStr << endl;
        //2. 解析请求： 消息体
        string limitCnt = req->form_kv()["limit"];
        if(limitCnt.empty()) {
            limitCnt = "15";//没传limit时给默认值, 否则SQL会拼成 "limit " 造成语法错误
        }

        //3. 校验登录态(先 Redis，未命中回查 MySQL)
        checkToken(username, tokenStr, series, [=](bool authed){
            if(!authed) {
                resp->set_status(401);
                resp->String("Not Login");
                return;
            }

            string mysqlurl(Config::instance().get("mysql_url"));
            auto mysqlTask = WFTaskFactory::create_mysql_task(mysqlurl, 1, 
            [=](WFMySQLTask * mysqltask){
                //0. 对任务的状态进行检测
                int state = mysqltask->get_state();
                int error = mysqltask->get_error();
                if(state != WFT_STATE_SUCCESS) {
                    printf("%s\n", WFGlobal::get_error_string(state, error));
                    resp->String("error");
                    return;
                }
                //1. 检测SQL语句是否存在语法错误
                auto mysqlResp = mysqltask->get_resp();
                if(mysqlResp->get_packet_type() == MYSQL_PACKET_ERROR) {
                    printf("ERROR %d: %s\n", mysqlResp->get_error_code(),
                           mysqlResp->get_error_msg().c_str());
                    resp->String("error");
                    return;
                }
                using namespace protocol;
                MySQLResultCursor cursor(mysqlResp);
                if(cursor.get_cursor_status() == MYSQL_STATUS_GET_RESULT) {
                    //读操作,获取用户的
                    vector<vector<MySQLCell>> matrix;
                    cursor.fetch_all(matrix);
                    using Json = nlohmann::json;
                    //初始化为数组: 没有文件时也要返回 "[]" 而不是 "null", 否则前端会当成错误
                    Json msgArr = Json::array();
                    for(size_t i = 0; i < matrix.size(); ++i) {
                        Json row;
                        row["FileHash"] = matrix[i][0].as_string();
                        row["FileName"] = matrix[i][1].as_string();
                        row["FileSize"] = matrix[i][2].as_ulonglong();
                        row["UploadAt"] = matrix[i][3].as_datetime();
                        row["LastUpdated"] = matrix[i][4].as_datetime();
                        msgArr.push_back(row);//在数组中添加一个元素,使用push_back即可
                    }
                    resp->String(msgArr.dump());
                } else {
                    //没有读取到正确的信息
                    resp->String("error");
                }
            });
            string sql("select file_sha1, file_name, file_size, upload_at, last_update from cloudisk.tbl_user_file where user_name = '");
            sql += username + "' limit " + limitCnt;
            cout << "\nsql:\n"  << sql << endl;
            mysqlTask->get_req()->set_query(sql);
            series->push_back(mysqlTask);
        });
    });    
}

void CloudiskServer::loadFileUploadModule()
{
    _httpserver.POST("/file/upload", 
    [this](const HttpReq *req, HttpResp * resp, SeriesWork * series){
        //1. 解析请求
        string username = req->query("username");
        string tokenStr = req->query("token");
        cout << "username:" << username << endl;
        cout << "token:" << tokenStr << endl;

        //2. 校验登录态(先 Redis，未命中回查 MySQL)，通过后才允许落盘
        checkToken(username, tokenStr, series, [=](bool authed){
            if(!authed) {
                resp->set_status(401);
                resp->String("Not Login");
                return;
            }

            //3. 解析请求：消息体
            if(req->content_type() == MULTIPART_FORM_DATA) {
                auto & form = req->form();
                auto it = form.find("file");
                if(it == form.end() || it->second.first.empty()) {
                    //请求体里没有 file 字段, 直接返回失败, 避免用空文件名去 open("tmp/")
                    resp->String("Upload Failed");
                    return;
                }
                string filename = it->second.first;
                string content = it->second.second;
                //4. 将数据写入服务器本地(目录从配置文件 upload_dir 读取)
                string uploadDir(Config::instance().get("upload_dir", "tmp"));
                mkdir(uploadDir.c_str(), 0755);
                string filepath = uploadDir + "/" + filename;
                //O_TRUNC: 同名文件重复上传时截断旧内容, 否则残留旧字节会影响文件大小与SHA1
                int fd = open(filepath.c_str(), O_CREAT|O_RDWR|O_TRUNC, 0664);
                if(fd < 0) {
                    perror("open");
                    resp->String("Upload Failed");
                    return;
                }
                //write可能只写一部分, 必须循环写直到写完
                size_t written = 0;
                while(written < content.size()) {
                    ssize_t ret = write(fd, content.data() + written, content.size() - written);
                    if(ret <= 0) {
                        perror("write");
                        close(fd);
                        resp->String("Upload Failed");
                        return;
                    }
                    written += static_cast<size_t>(ret);
                }
                close(fd);
                resp->String("upload Success");

                //5. 生成SHA1值
                Hash hash(filepath);
                string filehash = hash.sha1();
                cout << "filehash:" << filehash << endl;
                //6.将文件相关信息写入数据库MySQL中
                string mysqlurl(Config::instance().get("mysql_url"));
                auto mysqlTask = WFTaskFactory::create_mysql_task(mysqlurl, 1, nullptr);
                string sql("INSERT INTO cloudisk.tbl_user_file(user_name,file_sha1,file_size,file_name)VALUES('");
                sql += username + "','" + filehash + "', " + std::to_string(content.size()) + ",'" + filename + "')";
                cout << "\nsql:\n" << sql << endl;
                mysqlTask->get_req()->set_query(sql);
                series->push_back(mysqlTask);
            } else {
                //不是multipart/form-data的请求也要回应, 否则请求会一直挂起
                resp->String("Upload Failed");
            }
        });
    });    
}


void CloudiskServer::loadFileDownloadModule(){
    _httpserver.GET("/file/downloadurl", [](const HttpReq *req, HttpResp * resp){
        string filename = req->query("filename");
        cout << "filename: " << filename << endl;
        
        //将下载业务从服务器中分离出去，之后只需要产生一个下载链接就可以了
        //这要求我们还需要去部署一个下载服务器(地址从配置文件 download_base_url 读取)
        string downloadBase(Config::instance().get("download_base_url"));
        if(downloadBase.empty()) {
            resp->String("download_base_url 未配置");
            return;
        }
        string downloadURL = downloadBase + "/" + filename;
        resp->String(downloadURL);
    });
}

