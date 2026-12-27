// Compile the generated engine once, with a native adapter for its TU-local types.
#include <S3FileSystem.cpp>
#include "s3native.h"
#include "../libs3/nativeheaders.h"

namespace engine {
namespace {
struct NativeResponse : TLibS3XmlCallbackData { S3Result *out; };
S3Status readHeaders(const S3ResponseProperties *p,void *data) {
  auto &r=*static_cast<NativeResponse*>(data)->out;
  r.size=p->contentLength;
  r.modified=p->lastModified;
  if (p->eTag) r.etag=p->eTag;
  if (p->contentType) r.type=p->contentType;
  for (int i=0;i<p->metaDataCount;++i) {
    const auto &pair=p->metaData[i];
    if (pair.name && pair.value) r.metadata[pair.name]=pair.value;
  }
  return S3StatusOK;
}
// Form pointers to inherited protected members without casting the live filesystem.
struct NativeAccess : TS3FileSystem {
  static void run(TS3FileSystem &fs,S3Action action,const UnicodeString &bucket,
                  const std::string &key,const std::string &arg,S3Result &out,const S3Write &write) {
    auto context=(fs.*&NativeAccess::GetBucketContext)(bucket,UnicodeString());
    NativeResponse data;
    data.out=&out;
    (fs.*&NativeAccess::RequestInit)(data);
    const bool list=action==S3Action::List || action==S3Action::Versions;
    const bool restore=action==S3Action::Restore,copy=restore || action==S3Action::Copy;
    const bool remove=action==S3Action::Remove,put=action==S3Action::SetTags;
    const bool tags=put || action==S3Action::Tags,config=action==S3Action::Versioning;
    std::string query=list?arg:"";
    if (tags) query=arg.empty()?"tagging=":"tagging=&versionId="+arg;
    if (action==S3Action::VersionStat) query="versionId="+arg;
    NativeS3Headers headers{&data,restore?"?versionId="+arg:"",{},{}};
    NativeS3Scope scope(headers);
    if (put) data.Contents=RawByteString(write.body.c_str(),write.body.size());
    S3PutProperties props={"application/xml",write.digest.c_str(),nullptr,nullptr,nullptr,-1,S3CannedAclPrivate,0,nullptr,0};
    S3GetConditions guard={-1,-1,remove?arg.c_str():(restore || put)?write.match.c_str():nullptr,
                           copy && !restore?"*":nullptr};
    const bool get=list || config || action==S3Action::Tags;
    RequestParams params={
      get?HttpRequestTypeGET:copy?HttpRequestTypeCOPY:remove?HttpRequestTypeDELETE:put?HttpRequestTypePUT:HttpRequestTypeHEAD,
      context,list || config?nullptr:copy && !restore?arg.c_str():key.c_str(),
      query.empty()?nullptr:query.c_str(),config?"versioning":nullptr,
      copy?context.bucketName:nullptr,copy?key.c_str():nullptr,(copy || remove || put)?&guard:nullptr,
      0,0,put?&props:nullptr,readHeaders,put?LibS3XmlDataToCallback:nullptr,
      put?uint64_t(write.body.size()):0,(get || copy)?LibS3XmlDataCallback:nullptr,
      LibS3ResponseCompleteCallback,&data,fs.*&NativeAccess::FTimeout
    };
    request_perform(&params,fs.*&NativeAccess::FRequestContext);
    out.version=headers.version;
    out.storage=headers.storage;
    if (action==S3Action::Stat && (data.Status==S3StatusHttpErrorNotFound || data.Status==S3StatusErrorNoSuchKey)) {
      out.missing=true;
      return;
    }
    (fs.*&NativeAccess::CheckLibS3Error)(data,false);
    out.xml.assign(data.Contents.c_str(),data.Contents.Length());
  }
};
}
void runNativeS3(TS3FileSystem &fs,S3Action action,const UnicodeString &bucket,
                 const std::string &key,const std::string &arg,S3Result &out,const S3Write &write) {
  NativeAccess::run(fs,action,bucket,key,arg,out,write);
}
}
