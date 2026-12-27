// Compile the generated engine once, with a native adapter for its TU-local types.
#include <S3FileSystem.cpp>
#include "s3native.h"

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
                  const std::string &key,const std::string &arg,S3Result &out) {
    auto context=(fs.*&NativeAccess::GetBucketContext)(bucket,UnicodeString());
    NativeResponse data;
    data.out=&out;
    (fs.*&NativeAccess::RequestInit)(data);
    const bool list=action==S3Action::List,copy=action==S3Action::Copy,remove=action==S3Action::Remove;
    S3GetConditions guard={-1,-1,remove?arg.c_str():nullptr,copy?"*":nullptr};
    RequestParams params={
      list?HttpRequestTypeGET:copy?HttpRequestTypeCOPY:remove?HttpRequestTypeDELETE:HttpRequestTypeHEAD,
      context,list?nullptr:copy?arg.c_str():key.c_str(),list?arg.c_str():nullptr,nullptr,
      copy?context.bucketName:nullptr,copy?key.c_str():nullptr,(copy || remove)?&guard:nullptr,
      0,0,nullptr,readHeaders,nullptr,0,(list || copy)?LibS3XmlDataCallback:nullptr,
      LibS3ResponseCompleteCallback,&data,fs.*&NativeAccess::FTimeout
    };
    request_perform(&params,fs.*&NativeAccess::FRequestContext);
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
                 const std::string &key,const std::string &arg,S3Result &out) {
  NativeAccess::run(fs,action,bucket,key,arg,out);
}
}
