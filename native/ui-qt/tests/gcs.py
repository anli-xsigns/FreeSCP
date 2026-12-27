import base64,hashlib
from cloudmock import Cloud,run

race="dir/Ä #+.txt"
objects={"first":{"dir/a":b"old",race:b"a\0b","dir2/foreign":b"x"},"second":{"dir/a":b"elsewhere"}}
class Bucket(Cloud):
    def service(self):
        assert self.user=="owner"
        q=self.params
        b,key=self.route.replace("/upload/","/").split("/storage/v1/b/")[1].split("/o",1)
        files=objects[b]
        key=key[1:] or q.get("name","")
        def info(k):
            return dict(name=k,bucket=b,generation="11",size=str(len(files[k])),
                        md5Hash=base64.b64encode(hashlib.md5(files[k]).digest()).decode())
        if not key:
            prefix=q["prefix"]
            if prefix=="dir/denied/": return self.answer({},403)
            if prefix=="dir/expired/": return self.answer({},401)
            assert prefix=="dir/" and q["delimiter"]=="/"
            if q.get("pageToken")=="more":
                return self.answer(dict(kind="storage#objects",items=[info(race)]))
            return self.answer(dict(kind="storage#objects",items=[info("dir/a")],prefixes=["dir/sub/"],nextPageToken="more"))
        assert q["ifGenerationMatch"]==("11" if key in files else "0")
        if self.command=="GET": return self.answer(files[key],x_goog_generation="11")
        if key==race: return self.answer({},412)
        if self.command=="DELETE":
            del files[key]
            return self.answer(b"",204)
        files[key]=self.body
        self.answer(info(key))

def verify(root):
    assert (root/"out").read_bytes()==objects["first"]["dir/new"]==b"a\0b"
    assert (root/"second").read_bytes()==b"elsewhere"
    assert set(objects["first"])=={race,"dir/new","dir2/foreign"}
run(Bucket,"gcs",verify)
