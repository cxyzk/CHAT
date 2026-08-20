#ifndef PASSWORD_H
#define PASSWORD_H

#include <string>
#include <sodium.h>

// Argon2id 加盐密码哈希, 基于 libsodium (apt install libsodium-dev)
// crypto_pwhash_str 生成包含随机盐与参数的 $argon2id$ 串, 输出可存入 VARCHAR(255)
// 纯函数 + 无共享静态缓冲, 线程安全, 适合服务端线程池并发调用
inline bool ensureSodium()
{
    // C++11 static 局部初始化线程安全; sodium_init() 幂等, 多次/并发调用安全
    static const bool ok = (sodium_init() >= 0);
    return ok;
}

// 生成密码哈希 (Argon2id, 交互式安全等级: 登录延迟目标 <1s)
inline std::string hashPassword(const std::string &password)
{
    if (!ensureSodium()) return "";
    char out[crypto_pwhash_STRBYTES] = { 0 };   // 128 字节, 含存储 str 与 NUL
    if (crypto_pwhash_str(out, password.data(), password.size(),
                          crypto_pwhash_OPSLIMIT_INTERACTIVE,
                          crypto_pwhash_MEMLIMIT_INTERACTIVE) != 0)
        return "";
    return std::string(out);
}

// 校验密码与存储哈希是否匹配
inline bool verifyPassword(const std::string &password, const std::string &storedHash)
{
    if (!ensureSodium()) return false;
    return crypto_pwhash_str_verify(storedHash.c_str(), password.data(), password.size()) == 0;
}

#endif
