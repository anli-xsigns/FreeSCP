#pragma once
#include <string>
#include <map>
#include <cstdint>

namespace engine {
enum class S3Action { List, Stat, Copy, Remove, Tags, SetTags, Versions, Versioning, Restore, VersionStat };
struct S3Write {std::string body,digest,match;};
struct S3Result {
  std::string xml,etag,type,version,storage;
  std::map<std::string,std::string> metadata;
  uint64_t size=0;
  int64_t modified=0;
  bool missing=false;
};
}
