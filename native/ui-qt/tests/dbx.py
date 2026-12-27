import json,time,hashlib
from cloudmock import Cloud,run

calls=[]
timings={}
parts=[]
block=4*1024*1024
def digest(data):
    return hashlib.sha256(b"".join(hashlib.sha256(data[i:i+block]).digest() for i in range(0,len(data),block))).hexdigest()
def file(name,id):
    return {".tag":"file","name":name,"id":"id:"+id,"path_display":"/"+name,"rev":"old","size":3}
special=file("Ä #+.txt","unicode")
class Dropbox(Cloud):
    def service(self):
        path=self.route
        if path=="/2/users/get_current_account":
            return self.answer(dict(account_id=self.user,email=self.user+"@example.invalid"))
        assert self.user=="owner"
        arg=self.headers.get("Dropbox-API-Arg")
        o=json.loads(arg or self.body)
        op=path.split("/files/")[1]
        calls.append(op)
        if op=="list_folder":
            assert o["path"]==""
            return self.answer(dict(entries=[file("case","case")],has_more=True,cursor="page2"))
        if op=="list_folder/continue":
            assert o=={"cursor":"page2"}
            return self.answer(dict(entries=[special,file("other","other")],has_more=False))
        if op=="download":
            assert o["path"]=="id:unicode"
            return self.answer(b"a\0b",Dropbox_API_Result=json.dumps(dict(special,content_hash=digest(b"a\0b"))))
        if op=="move_v2":
            assert o==dict(from_path="id:case",to_path="/Case",autorename=False)
            return self.answer(dict(metadata=file("Case","case")))
        if op=="create_folder_v2":
            name=o["path"]
            if name in ("/pause","/limit"):
                t=timings.setdefault(name,[])
                t.append(time.monotonic())
                if len(t)==1 or name=="/limit": return self.answer({},429,Retry_After="1")
            return self.answer(dict(metadata={"path_display":name}))
        if op=="delete_v2":
            assert o==dict(path="id:unicode",parent_rev="old")
            return self.answer(dict(metadata=special))
        if op=="upload_session/start":
            parts.append(self.body)
            return self.answer(dict(session_id="chunk"))
        if op=="upload_session/finish":
            assert o["cursor"]==dict(session_id="chunk",offset=block)
            parts.append(self.body)
            data=b"".join(parts)
            assert data==b"z"*(5*1024*1024)
            o=o["commit"]
        else:
            assert op=="upload" and self.body==b"a\0b"
            data=self.body
        if o["mode"]!="add":
            assert o["mode"]=={".tag":"update","update":"old"} and o["path"]==special["path_display"]
            return self.answer({},409)
        assert not o["autorename"] and o["strict_conflict"]
        return self.answer(dict(path_display=o["path"],rev="new",content_hash=digest(data)))

def verify(root):
    assert (root/"out").read_bytes()==b"a\0b"
    assert len(timings)==2 and all(len(t)==2 and t[1]-t[0]>=0.99 for t in timings.values())
    assert calls.count("upload")==2 and len(parts)==2 and calls.count("delete_v2")==1
run(Dropbox,"dbx",verify)
