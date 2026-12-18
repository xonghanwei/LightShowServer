#ifndef LS_PROJECT_CRYPTO_H
#define LS_PROJECT_CRYPTO_H

#include <QByteArray>

namespace ls {

/**
 * 项目文件加密：
 * 项目以 JSON 组织，但落盘时用 AES-256-CBC 加密，密钥编译在程序里，
 * 只有本程序能解密；文件头带魔数与完整性校验，别的工具打开是乱码。
 *
 * 文件格式：
 *   [0..7]   魔数 "LSPROJ01"
 *   [8..23]  随机 IV（16 字节）
 *   [24..27] 明文长度（大端）
 *   [28..43] HMAC-SHA256 前 16 字节（覆盖文件头与密文）
 *   [44..]   AES-256-CBC 密文（PKCS#7 填充）
 */

/** 项目文件魔数。 */
QByteArray projectFileMagic();

/** 加密：明文 JSON → 可落盘的项目文件内容。 */
QByteArray encryptProjectData(const QByteArray &plain);

/** 解密：项目文件内容 → 明文 JSON；不是本程序的文件时 ok 为 false。 */
QByteArray decryptProjectData(const QByteArray &data, bool *ok = nullptr);

/** 是否是加密的项目文件。 */
bool isEncryptedProjectFile(const QByteArray &data);

/** 加密（指定密钥）：供标准向量测试与外部工具使用。 */
QByteArray encryptProjectDataWithKey(const QByteArray &plain, const QByteArray &key);
/** 解密（指定密钥）：供标准向量测试与外部工具使用。 */
QByteArray decryptProjectDataWithKey(const QByteArray &data, const QByteArray &key,
                                     bool *ok = nullptr);

} // namespace ls

#endif // LS_PROJECT_CRYPTO_H
