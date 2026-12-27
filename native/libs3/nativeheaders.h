#pragma once
#include <string>

struct NativeS3Headers {
  void *data;
  std::string suffix,version,storage;
};
inline thread_local NativeS3Headers *nativeS3Headers=nullptr;
struct NativeS3Scope {
  NativeS3Headers *previous=nativeS3Headers;
  explicit NativeS3Scope(NativeS3Headers &headers) {nativeS3Headers=&headers;}
  ~NativeS3Scope() {nativeS3Headers=previous;}
};
