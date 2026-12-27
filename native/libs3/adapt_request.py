"""Add native header hooks before signing without changing the Windows library."""
from pathlib import Path
import sys

src=Path(sys.argv[1]).read_text()
def insert(before,code):
    global src
    if src.count(before)!=1:
        raise RuntimeError("Review updated libs3 request layout")
    src=src.replace(before,code+"\n        "+before)

insert("response_headers_handler_add", """
        if (nativeS3Headers && nativeS3Headers->data==request->callbackData) {
            if (!strcasecmp(header_name,"x-amz-version-id")) nativeS3Headers->version=header_value;
            if (!strcasecmp(header_name,"x-amz-storage-class")) nativeS3Headers->storage=header_value;
        }""")
insert('append_amz_header(values, 0, "x-amz-copy-source", bucketKey);', """
            if (nativeS3Headers && nativeS3Headers->data==params->callbackData &&
                !nativeS3Headers->suffix.empty()) {
                if (strlen(bucketKey)+nativeS3Headers->suffix.size()>=sizeof(bucketKey))
                    return S3StatusUriTooLong;
                strcat(bucketKey,nativeS3Headers->suffix.c_str());
            }""")
Path(sys.argv[2]).write_text('#include "nativeheaders.h"\n#include <strings.h>\n'+src)
