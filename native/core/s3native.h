#pragma once
#include <string>
#include <map>
#include <cstdint>

namespace engine {
enum class S3Action { List, Stat, Copy, Remove };
struct S3Result {
  std::string xml,etag,type;
  std::map<std::string,std::string> metadata;
  uint64_t size=0;
  int64_t modified=0;
  bool missing=false;
};
}
