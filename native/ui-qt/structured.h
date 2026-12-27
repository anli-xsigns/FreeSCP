#pragma once
#include "editorpreview.h"
#include "editortext.h"
#include "vendor/libyaml/yaml.h"
#include <QXmlStreamReader>

namespace structured {
struct Result {
  QString error;
  int line=1,column=1;
  std::optional<QString> output;
};
inline QString limit(){return FscText::tr("Document exceeds the size or nesting limit.");}
inline Result json(QString s,QString unit){
  auto bytes=s.toUtf8();
  QJsonParseError err;
  QJsonDocument::fromJson("["+bytes+"]",&err);
  auto failure=[&](int offset,QString reason){
    auto head=QString::fromUtf8(bytes.left(qMax(0,offset)));
    return Result{reason,int(head.count('\n'))+1,int(head.size()-head.lastIndexOf('\n'))};
  };
  if(err.error!=QJsonParseError::NoError) return failure(err.offset-1,err.errorString());
  // Preserve the original number and string tokens, including big integers.
  QString out;
  int depth=0;
  bool quoted=false,escape=false;
  QChar prev;
  for(int i=0;i<s.size();++i){
    auto ch=s.at(i);
    if(quoted){
      out+=ch;
      if(escape) escape=false;
      else if(ch=='\\') escape=true;
      else if(ch=='"') quoted=false;
      prev=ch;continue;
    }
    if(ch.isSpace()) continue;
    if(ch==',' && !depth) return failure(s.left(i).toUtf8().size(),FscText::tr("Expected one JSON value."));
    bool close=ch==']' || ch=='}';
    bool open=prev=='[' || prev=='{';
    if(close) --depth;
    if((close && !open) || (open && !close) || prev==',') out+='\n'+unit.repeated(depth);
    if(ch=='[' || ch=='{') if(++depth>64) return {limit()};
    out+=ch;
    if(ch==':') out+=' ';
    quoted=ch=='"';prev=ch;
    if(out.size()>8*1024*1024) return {limit()};
  }
  if(out.isEmpty()) return {FscText::tr("Expected one JSON value.")};
  return {{},1,1,out};
}
inline Result xml(QString s,QString unit){
  if(s.contains("<!DOCTYPE")) return {FscText::tr("Document type and entity references are disabled.")};
  QXmlStreamReader reader(s);
  reader.setEntityExpansionLimit(128);
  int depth=0;
  bool safe=true;
  QString out;
  QList<int> content;
  QXmlStreamWriter writer(&out);
  writer.setAutoFormatting(true);writer.setAutoFormattingIndent(unit=="\t"?-1:unit.size());
  auto error=[&](QString why){return Result{why,int(reader.lineNumber()),qMax(1,int(reader.columnNumber()))};};
  while(!reader.atEnd()){
    reader.readNext();
    if(reader.isDTD() || reader.isEntityReference()) return error(FscText::tr("Document type and entity references are disabled."));
    if(reader.isStartElement()){
      if(++depth>64) return error(limit());
      if(!content.isEmpty()) content.last()|=1;
      content.append(0);
      if(reader.attributes().hasAttribute("xml:space") || !reader.namespaceDeclarations().isEmpty()) safe=false;
    }
    if(reader.isEndElement()){
      --depth;
      if(content.takeLast()==3) safe=false;
    }
    if(reader.isCharacters() && !content.isEmpty()){
      if(reader.isWhitespace() || reader.isCDATA()) safe=false;
      else content.last()|=2;
    }
    if(reader.isStartDocument() || reader.isEndDocument() || reader.hasError()) continue;
    if(safe) writer.writeCurrentToken(reader);
    if(out.size()>8*1024*1024) return error(limit());
  }
  if(reader.hasError()) return error(reader.errorString());
  if(!safe || s.trimmed().startsWith("<?xml")) return {};
  return {{},1,1,out.trimmed()};
}
inline Result yaml(QString s,int width,QByteArray &signature,bool format){
  yaml_parser_t parser;
  if(!yaml_parser_initialize(&parser)) return {limit()};
  auto cleanup=qScopeGuard([&]{yaml_parser_delete(&parser);});
  auto bytes=s.toUtf8();
  yaml_parser_set_input_string(&parser,reinterpret_cast<const unsigned char*>(bytes.constData()),bytes.size());
  auto lines=s.split('\n');
  QSet<int> protectedLines;
  QList<int> levels;
  QDataStream events(&signature,QIODevice::WriteOnly);
  bool safe=true;
  int depth=0;
  for(int n=0;;++n){
    if(n>150000) return {limit()};
    yaml_event_t e;
    if(!yaml_parser_parse(&parser,&e)) return {QString::fromUtf8(parser.problem),int(parser.problem_mark.line)+1,int(parser.problem_mark.column)+1};
    auto done=qScopeGuard([&]{yaml_event_delete(&e);});
    events<<int(e.type);
    if(e.type==YAML_STREAM_END_EVENT) break;
    if(e.type==YAML_ALIAS_EVENT) safe=false;
    if(e.type==YAML_MAPPING_START_EVENT || e.type==YAML_SEQUENCE_START_EVENT){
      if(++depth>64) return {limit(),int(e.start_mark.line)+1,1};
      if(e.type==YAML_MAPPING_START_EVENT ? e.data.mapping_start.anchor || e.data.mapping_start.tag :
                                            e.data.sequence_start.anchor || e.data.sequence_start.tag) safe=false;
    }
    if(e.type==YAML_MAPPING_END_EVENT || e.type==YAML_SEQUENCE_END_EVENT) --depth;
    if(e.type==YAML_SCALAR_EVENT){
      if(e.data.scalar.anchor || e.data.scalar.tag) safe=false;
      events<<int(e.data.scalar.style)<<QByteArray(reinterpret_cast<char*>(e.data.scalar.value),e.data.scalar.length);
      for(size_t i=e.start_mark.line+1;i<=e.end_mark.line && i<size_t(lines.size());++i) protectedLines.insert(int(i));
    }
  }
  if(!safe || !format) return {};
  for(int i=0;i<lines.size();++i){
    auto &line=lines[i];
    if(protectedLines.contains(i) || line.trimmed().isEmpty() || line.trimmed().startsWith('#')) continue;
    int spaces=0;
    while(spaces<line.size() && line[spaces]==' ') ++spaces;
    while(!levels.isEmpty() && levels.last()>spaces) levels.removeLast();
    if(levels.isEmpty() || levels.last()!=spaces) levels.append(spaces);
    if(levels.size()>65) return {limit()};
    line=QString((levels.size()-1)*width,' ')+line.mid(spaces);
  }
  auto candidate=lines.join("\n");
  QByteArray check;
  if(candidate.size()>8*1024*1024 || !yaml(candidate,width,check,false).error.isEmpty() || check!=signature) return {};
  return {{},1,1,candidate};
}
inline Result parse(QString mode,QString s,QString unit,int width){
  if(s.size()>1024*1024 || s.count('\n')>50000) return {limit()};
  Result result;
  if(mode=="JSON") result=json(s,unit);
  else if(mode=="XML") result=xml(s,unit);
  else if(mode=="YAML"){QByteArray signature;result=yaml(s,width,signature,true);}
  else return {FscText::tr("Select JSON, XML or YAML in the language list.")};
  if(result.output && s.endsWith('\n') && !result.output->endsWith('\n')) *result.output+='\n';
  return result;
}
inline void check(EditorText *edit,bool format){
  auto c=edit->textCursor();c.select(QTextCursor::Document);
  auto before=editorpreview::selected(c);
  auto mode=edit->property("syntaxMode").toString();
  auto result=parse(mode,before,edit->indentation(),edit->indentWidth());
  if(!result.error.isEmpty()){
    QMessageBox box(QMessageBox::Warning,FscText::tr("Check syntax"),
      FscText::tr("Line %1, column %2\n%3").arg(result.line).arg(result.column).arg(result.error),QMessageBox::Close,edit);
    box.setTextFormat(Qt::PlainText);
    auto go=box.addButton(FscText::tr("Go to error"),QMessageBox::ActionRole);
    box.exec();
    if(box.clickedButton()==go){
      auto block=edit->document()->findBlockByNumber(qBound(1,result.line,edit->blockCount())-1);
      c.setPosition(block.position()+qBound(0,result.column-1,block.length()-1));
      edit->setTextCursor(c);edit->centerCursor();edit->setFocus();
    }
    return;
  }
  if(!format || !result.output){
    QMessageBox::information(edit,mode,format?FscText::tr("Valid syntax. Safe formatting is unavailable for this structure."):
      FscText::tr("No syntax errors."));return;
  }
  editorpreview::review(edit,c,before,*result.output,FscText::tr("Current editor text"),mode,!edit->isReadOnly(),false,
                        [edit]{return !edit->isReadOnly();});
}
}
