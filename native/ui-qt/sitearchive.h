#pragma once
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <memory>

namespace siteArchive {
// v1: magic/version, random salt, nonce, ciphertext, authentication tag.
// The entire fixed header is also authenticated. No file-supplied cost parameters.
inline const QByteArray magic("FreeSCP-backup-v1\n");
constexpr int limit=16*1024*1024;
constexpr int saltSize=16,nonceSize=12,tagSize=16;
inline const int headerSize=magic.size()+saltSize+nonceSize;

inline QByteArray process(const QByteArray &input,const QByteArray &password,bool encrypt)
{
  if (password.isEmpty() || input.isEmpty() || input.size()>limit ||
      (!encrypt && (!input.startsWith(magic) || input.size()<=headerSize+tagSize))) return {};
  QByteArray head=encrypt?magic+QByteArray(saltSize+nonceSize,0):input.left(headerSize);
  auto *salt=reinterpret_cast<unsigned char *>(head.data()+magic.size());
  if (encrypt && RAND_bytes(salt,saltSize+nonceSize)!=1) return {};
  using Context=std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)>;
  Context ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
  if (!ctx) return {};
  unsigned char key[32]={};
  const bool ready=PKCS5_PBKDF2_HMAC(password.constData(),password.size(),salt,saltSize,600000,
                                     EVP_sha256(),sizeof key,key)==1 &&
    EVP_CipherInit_ex(ctx.get(),EVP_aes_256_gcm(),nullptr,key,salt+saltSize,encrypt)==1;
  OPENSSL_cleanse(key,sizeof key);
  if (!ready) return {};
  int count=0,tail=0;
  if (EVP_CipherUpdate(ctx.get(),nullptr,&count,reinterpret_cast<const unsigned char *>(head.constData()),head.size())!=1) return {};
  const int length=encrypt?input.size():input.size()-headerSize-tagSize;
  const auto *src=reinterpret_cast<const unsigned char *>(input.constData())+(encrypt?0:headerSize);
  QByteArray output(length+EVP_MAX_BLOCK_LENGTH,0);
  auto *dst=reinterpret_cast<unsigned char *>(output.data());
  QByteArray tag=encrypt?QByteArray(tagSize,0):input.right(tagSize);
  if (EVP_CipherUpdate(ctx.get(),dst,&count,src,length)!=1 ||
      (!encrypt && EVP_CIPHER_CTX_ctrl(ctx.get(),EVP_CTRL_GCM_SET_TAG,tagSize,tag.data())!=1) ||
      EVP_CipherFinal_ex(ctx.get(),dst+count,&tail)!=1) {
    OPENSSL_cleanse(dst,output.size());
    return {};
  }
  output.resize(count+tail);
  if (!encrypt) return output;
  if (EVP_CIPHER_CTX_ctrl(ctx.get(),EVP_CTRL_GCM_GET_TAG,tagSize,tag.data())!=1 ||
      headerSize+output.size()+tagSize>limit) return {};
  return head+output+tag;
}

inline QByteArray seal(const QJsonObject &doc,const QByteArray &password)
{
  if (doc.isEmpty()) return {};
  auto bytes=QJsonDocument(doc).toJson(QJsonDocument::Compact);
  auto out=process(bytes,password,true);
  bytes.fill(0);
  return out;
}

inline QJsonObject open(const QByteArray &data,const QByteArray &password)
{
  auto bytes=process(data,password,false);
  auto doc=QJsonDocument::fromJson(bytes).object();
  bytes.fill(0);
  return doc;
}
}
