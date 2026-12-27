import hashlib,json
from cloudmock import Cloud,run

actions=[]
def item(id,name="same",kind="binary"):
    return dict(id=id,name=name,version="7",size="3",parents=["start"],
                mimeType="application/vnd.google-apps."+kind if kind!="binary" else "application/octet-stream",
                capabilities=dict(canListChildren=True,canAddChildren=True,canRename=True,canDownload=True,canTrash=True))
class Drive(Cloud):
    def service(self):
        assert self.user=="owner"
        path=self.route
        q=self.params
        key=path.split("/")[-1]
        if path.startswith("/upload/"):
            assert b"a\0b" in self.body and b'"parents":["start"]' in self.body
            actions.append("upload")
            return self.answer(dict(item("new","new"),md5Checksum=hashlib.md5(b"a\0b").hexdigest()))
        if self.command=="POST":
            assert json.loads(self.body)["parents"]==["start"]
            actions.append("folder")
            return self.answer(item("made","folder","folder"))
        if self.command=="PATCH":
            change=json.loads(self.body)
            actions.append((key,change))
            return self.answer(dict(item(key),**change))
        if key=="forbidden": return self.answer({},403)
        if key=="start": return self.answer(item(key,"root","folder"))
        if key=="files":
            assert "'start' in parents" in q["q"]
            if "name =" in q["q"]: return self.answer(dict(files=[item("one")] if "taken" in q["q"] else []))
            if q.get("pageToken")=="next":
                doc=dict(item("doc","notes","document"),exportLinks={"application/pdf":"ignored"})
                return self.answer(dict(files=[item("two"),item("link","link","shortcut"),item("locked","doc","form"),doc]))
            return self.answer(dict(files=[item("one"),item("two")],nextPageToken="next"))
        if key=="export":
            assert "/doc/" in path and q["mimeType"]=="application/pdf"
            return self.answer(b"%PDF")
        if q.get("alt")=="media":
            assert key=="two"
            return self.answer(b"a\0b")
        self.answer(item(key))

def verify(root):
    assert (root/"out").read_bytes()==b"a\0b" and (root/"pdf").read_bytes()==b"%PDF"
    assert not (root/"cancel").exists()
    assert actions==["upload","folder",("two",{"name":"renamed"}),("one",{"trashed":True})]
run(Drive,"gdrive",verify)
