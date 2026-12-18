#include "lightshow/ProjectCrypto.h"

#include <QMessageAuthenticationCode>
#include <QCryptographicHash>
#include <QRandomGenerator>

#include <cstring>

namespace ls {
namespace {

// ---------------------------------------------------------------- AES-256

inline quint8 rotl8(quint8 x, int s)
{
    return static_cast<quint8>((x << s) | (x >> (8 - s)));
}

/** GF(2^8) 乘法。 */
quint8 gmul(quint8 a, quint8 b)
{
    quint8 p = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1)
            p ^= a;
        const bool high = (a & 0x80) != 0;
        a = static_cast<quint8>(a << 1);
        if (high)
            a ^= 0x1b;
        b = static_cast<quint8>(b >> 1);
    }
    return p;
}

/** S 盒与逆 S 盒：按标准定义生成（乘法逆 + 仿射变换）。 */
struct AesTables {
    quint8 sbox[256];
    quint8 invSbox[256];

    AesTables()
    {
        for (int i = 0; i < 256; ++i) {
            quint8 inv = 0;
            if (i != 0) {
                for (int j = 1; j < 256; ++j) {
                    if (gmul(static_cast<quint8>(i), static_cast<quint8>(j)) == 1) {
                        inv = static_cast<quint8>(j);
                        break;
                    }
                }
            }
            const quint8 s = inv ^ rotl8(inv, 1) ^ rotl8(inv, 2) ^ rotl8(inv, 3)
                             ^ rotl8(inv, 4) ^ 0x63;
            sbox[i] = s;
            invSbox[s] = static_cast<quint8>(i);
        }
    }
};

const AesTables &aesTables()
{
    static AesTables tables;
    return tables;
}

/** AES-256（14 轮）加解密。 */
class Aes256 {
public:
    void setKey(const quint8 *key)
    {
        const int nk = 8;                       // 密钥 32 字节 = 8 个字
        const int words = 4 * (m_rounds + 1);    // 60 个字
        QByteArray schedule(words * 4, Qt::Uninitialized);
        quint8 *rk = reinterpret_cast<quint8 *>(schedule.data());
        std::memcpy(rk, key, 32);
        quint8 rcon = 1;
        for (int i = nk; i < words; ++i) {
            quint8 t[4];
            std::memcpy(t, rk + (i - 1) * 4, 4);
            if (i % nk == 0) {
                const quint8 first = t[0];
                t[0] = aesTables().sbox[t[1]];
                t[1] = aesTables().sbox[t[2]];
                t[2] = aesTables().sbox[t[3]];
                t[3] = aesTables().sbox[first];
                t[0] ^= rcon;
                rcon = gmul(rcon, 2);
            } else if (i % nk == 4) {
                for (int k = 0; k < 4; ++k)
                    t[k] = aesTables().sbox[t[k]];
            }
            for (int k = 0; k < 4; ++k)
                rk[i * 4 + k] = static_cast<quint8>(rk[(i - nk) * 4 + k] ^ t[k]);
        }
        m_schedule = schedule;
    }

    void encryptBlock(const quint8 *in, quint8 *out) const
    {
        quint8 s[16];
        std::memcpy(s, in, 16);
        addRoundKey(s, 0);
        for (int round = 1; round < m_rounds; ++round) {
            subBytes(s);
            shiftRows(s);
            mixColumns(s);
            addRoundKey(s, round);
        }
        subBytes(s);
        shiftRows(s);
        addRoundKey(s, m_rounds);
        std::memcpy(out, s, 16);
    }

    void decryptBlock(const quint8 *in, quint8 *out) const
    {
        quint8 s[16];
        std::memcpy(s, in, 16);
        addRoundKey(s, m_rounds);
        for (int round = m_rounds - 1; round > 0; --round) {
            invShiftRows(s);
            invSubBytes(s);
            addRoundKey(s, round);
            invMixColumns(s);
        }
        invShiftRows(s);
        invSubBytes(s);
        addRoundKey(s, 0);
        std::memcpy(out, s, 16);
    }

private:
    void addRoundKey(quint8 *s, int round) const
    {
        const quint8 *rk = reinterpret_cast<const quint8 *>(m_schedule.constData())
                           + round * 16;
        for (int i = 0; i < 16; ++i)
            s[i] = static_cast<quint8>(s[i] ^ rk[i]);
    }

    void subBytes(quint8 *s) const
    {
        const AesTables &t = aesTables();
        for (int i = 0; i < 16; ++i)
            s[i] = t.sbox[s[i]];
    }

    void invSubBytes(quint8 *s) const
    {
        const AesTables &t = aesTables();
        for (int i = 0; i < 16; ++i)
            s[i] = t.invSbox[s[i]];
    }

    static void shiftRows(quint8 *s)
    {
        quint8 tmp = s[1];
        s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = tmp;
        tmp = s[2]; s[2] = s[10]; s[10] = tmp;
        tmp = s[6]; s[6] = s[14]; s[14] = tmp;
        tmp = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = tmp;
    }

    static void invShiftRows(quint8 *s)
    {
        quint8 tmp = s[13];
        s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = tmp;
        tmp = s[2]; s[2] = s[10]; s[10] = tmp;
        tmp = s[6]; s[6] = s[14]; s[14] = tmp;
        tmp = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = tmp;
    }

    static void mixColumns(quint8 *s)
    {
        for (int c = 0; c < 4; ++c) {
            quint8 *p = s + c * 4;
            const quint8 a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
            p[0] = static_cast<quint8>(gmul(a0, 2) ^ gmul(a1, 3) ^ a2 ^ a3);
            p[1] = static_cast<quint8>(a0 ^ gmul(a1, 2) ^ gmul(a2, 3) ^ a3);
            p[2] = static_cast<quint8>(a0 ^ a1 ^ gmul(a2, 2) ^ gmul(a3, 3));
            p[3] = static_cast<quint8>(gmul(a0, 3) ^ a1 ^ a2 ^ gmul(a3, 2));
        }
    }

    static void invMixColumns(quint8 *s)
    {
        for (int c = 0; c < 4; ++c) {
            quint8 *p = s + c * 4;
            const quint8 a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
            p[0] = static_cast<quint8>(gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9));
            p[1] = static_cast<quint8>(gmul(a0, 9) ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13));
            p[2] = static_cast<quint8>(gmul(a0, 13) ^ gmul(a1, 9) ^ gmul(a2, 14) ^ gmul(a3, 11));
            p[3] = static_cast<quint8>(gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9) ^ gmul(a3, 14));
        }
    }

    int m_rounds = 14;
    QByteArray m_schedule;
};

/** 项目文件密钥：材料编译在程序里，SHA-256 派生出 AES-256 的 32 字节密钥。 */
QByteArray projectKey()
{
    static const char material[] = "LightShow.Project.File.Key.v1";
    return QCryptographicHash::hash(QByteArray(material, sizeof(material) - 1),
                                    QCryptographicHash::Sha256);
}

const char kMagic[] = "LSPROJ01";
constexpr int kMagicSize = 8;
constexpr int kIvSize = 16;
constexpr int kTagSize = 16;
constexpr int kHeaderSize = kMagicSize + kIvSize + 4 + kTagSize;   // 44

void appendBe32(QByteArray &out, quint32 value)
{
    out.append(static_cast<char>((value >> 24) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>(value & 0xFF));
}

quint32 readBe32(const QByteArray &data, int offset)
{
    const auto *p = reinterpret_cast<const quint8 *>(data.constData() + offset);
    return (static_cast<quint32>(p[0]) << 24) | (static_cast<quint32>(p[1]) << 16)
         | (static_cast<quint32>(p[2]) << 8) | static_cast<quint32>(p[3]);
}

} // namespace

QByteArray projectFileMagic()
{
    return QByteArray(kMagic, kMagicSize);
}

bool isEncryptedProjectFile(const QByteArray &data)
{
    return data.size() > kHeaderSize && data.startsWith(projectFileMagic());
}

QByteArray encryptProjectData(const QByteArray &plain)
{
    return encryptProjectDataWithKey(plain, projectKey());
}

QByteArray encryptProjectDataWithKey(const QByteArray &plain, const QByteArray &key)
{
    // 随机 IV：同一个项目多次保存的密文不同。
    QByteArray iv(kIvSize, Qt::Uninitialized);
    QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(iv.data()),
                                         reinterpret_cast<quint32 *>(iv.data()) + 4);

    // PKCS#7 填充。
    QByteArray padded = plain;
    const int pad = 16 - (plain.size() % 16);
    padded.append(static_cast<char>(pad), pad);

    Aes256 aes;
    aes.setKey(reinterpret_cast<const quint8 *>(key.constData()));

    QByteArray cipher;
    cipher.reserve(padded.size());
    QByteArray previous = iv;
    for (int offset = 0; offset < padded.size(); offset += 16) {
        quint8 block[16];
        for (int i = 0; i < 16; ++i)
            block[i] = static_cast<quint8>(padded.at(offset + i))
                       ^ static_cast<quint8>(previous.at(i));
        quint8 out[16];
        aes.encryptBlock(block, out);
        cipher.append(reinterpret_cast<const char *>(out), 16);
        previous = QByteArray(reinterpret_cast<const char *>(out), 16);
    }

    QByteArray header = projectFileMagic();
    header.append(iv);
    appendBe32(header, static_cast<quint32>(plain.size()));

    // 完整性校验：文件头与密文一起算 HMAC-SHA256，取前 16 字节。
    QMessageAuthenticationCode mac(QCryptographicHash::Sha256, key);
    mac.addData(header);
    mac.addData(cipher);
    const QByteArray tag = mac.result().left(kTagSize);

    header.append(tag);
    header.append(cipher);
    return header;
}

QByteArray decryptProjectData(const QByteArray &data, bool *ok)
{
    return decryptProjectDataWithKey(data, projectKey(), ok);
}

QByteArray decryptProjectDataWithKey(const QByteArray &data, const QByteArray &key, bool *ok)
{
    if (ok)
        *ok = false;
    if (!isEncryptedProjectFile(data))
        return QByteArray();
    if (key.size() != 32)
        return QByteArray();

    const QByteArray header = data.left(kHeaderSize);
    const QByteArray iv = header.mid(kMagicSize, kIvSize);
    const quint32 plainSize = readBe32(header, kMagicSize + kIvSize);
    const QByteArray tag = header.mid(kMagicSize + kIvSize + 4, kTagSize);
    const QByteArray cipher = data.mid(kHeaderSize);

    // 先验完整性：文件被改过或不是本程序写的，直接拒绝。
    QMessageAuthenticationCode mac(QCryptographicHash::Sha256, key);
    mac.addData(header.left(kMagicSize + kIvSize + 4));
    mac.addData(cipher);
    if (mac.result().left(kTagSize) != tag)
        return QByteArray();

    Aes256 aes;
    aes.setKey(reinterpret_cast<const quint8 *>(key.constData()));

    QByteArray padded;
    padded.reserve(cipher.size());
    QByteArray previous = iv;
    for (int offset = 0; offset + 16 <= cipher.size(); offset += 16) {
        quint8 block[16];
        std::memcpy(block, cipher.constData() + offset, 16);
        quint8 out[16];
        aes.decryptBlock(block, out);
        for (int i = 0; i < 16; ++i)
            padded.append(static_cast<char>(static_cast<quint8>(out[i])
                                            ^ static_cast<quint8>(previous.at(i))));
        previous = cipher.mid(offset, 16);
    }

    // 去 PKCS#7 填充。
    if (padded.isEmpty())
        return QByteArray();
    const int pad = static_cast<quint8>(padded.at(padded.size() - 1));
    if (pad < 1 || pad > 16 || pad > padded.size())
        return QByteArray();
    for (int i = padded.size() - pad; i < padded.size(); ++i) {
        if (static_cast<quint8>(padded.at(i)) != pad)
            return QByteArray();
    }
    padded.chop(pad);
    if (plainSize > 0 && padded.size() != static_cast<int>(plainSize))
        return QByteArray();
    if (ok)
        *ok = true;
    return padded;
}

} // namespace ls
