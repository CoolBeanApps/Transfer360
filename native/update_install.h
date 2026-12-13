#ifndef TRANSFER360_UPDATE_INSTALL_H
#define TRANSFER360_UPDATE_INSTALL_H
#include "sha256.h"
#include <stdexcept>
namespace t360 {
static const char*updateFiles[]={"assets/FONT-LICENSE.txt","assets/font.png","assets/icon.svg","assets/white.png","updater.xex","default.xex"};
struct UpdateFile{std::string path,digest;U64 size;};
struct UpdateFS{
 virtual ~UpdateFS(){}
 virtual bool has(const std::string&path)=0;
 virtual std::string read(const std::string&path)=0;
 virtual void put(const std::string&path,const std::string&data)=0; // durable atomic replacement
 virtual void remove(const std::string&path)=0;
};
static std::vector<UpdateFile> updateManifest(const std::string&text,std::string&version,bool backup=false){
 std::vector<std::string>lines=split(text,'\n');
 if(text.size()>8192||lines.size()!=8||!lines[7].empty())throw std::runtime_error("Invalid update manifest");
 std::vector<std::string>head=split(lines[0],'\t');
 if(head.size()!=2||head[0]!="TRANSFER360_UPDATE_V1"||head[1].empty()||head[1].size()>64||head[1].find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-")!=std::string::npos)throw std::runtime_error("Invalid update manifest version");
 version=head[1];std::vector<UpdateFile>files;U64 total=0;
 for(int i=0;i<6;++i){std::vector<std::string>v=split(lines[i+1],'\t');
  if(v.size()!=3||v[0]!=updateFiles[i]||v[1].empty()||v[1].size()>8||v[1].find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("Invalid update path or size");
  UpdateFile f;f.path=v[0];f.size=(U64)strtoul(v[1].c_str(),NULL,10);f.digest=v[2];
  bool absent=backup&&f.size==0&&f.digest=="-";
  if(!absent&&(f.size>16*1024*1024||(!backup&&f.size==0)||f.digest.size()!=64||f.digest.find_first_not_of("0123456789abcdef")!=std::string::npos))throw std::runtime_error("Invalid update checksum");
  total+=f.size;if(total>32*1024*1024)throw std::runtime_error("Update is too large");files.push_back(f);
 }return files;
}
static std::string checkedUpdateFile(UpdateFS&fs,const std::string&root,const UpdateFile&file){
 std::string data=fs.read(root+file.path);
 if((U64)data.size()!=file.size||sha256(data)!=file.digest)throw std::runtime_error("Update file checksum mismatch");
 return data;
}
static void restoreUpdate(UpdateFS&fs){
 std::string version;std::vector<UpdateFile>files=updateManifest(fs.read("update-backup/manifest.txt"),version,true);
 // Check every backup before touching any current file. Restoration is repeatable.
 for(size_t i=0;i<files.size();++i)if(files[i].digest!="-")checkedUpdateFile(fs,"update-backup/",files[i]);
 for(size_t i=0;i<files.size();++i){if(files[i].digest=="-")fs.remove(files[i].path);else{fs.put(files[i].path,checkedUpdateFile(fs,"update-backup/",files[i]));checkedUpdateFile(fs,"",files[i]);}}
 fs.remove("update-stage/transaction.txt");
}
static void installUpdate(UpdateFS&fs){
 if(fs.has("update-stage/transaction.txt")){restoreUpdate(fs);throw std::runtime_error("An interrupted update was rolled back. Your previous version is restored.");}
 std::string version;std::vector<UpdateFile>files=updateManifest(fs.read("update-stage/manifest.txt"),version);
 for(size_t i=0;i<files.size();++i){std::string data=checkedUpdateFile(fs,"update-stage/",files[i]);if(files[i].path.find(".xex")!=std::string::npos&&data.compare(0,4,"XEX2")!=0)throw std::runtime_error("Invalid Xbox executable");}
 std::string backup="TRANSFER360_UPDATE_V1\t"+version+"\n";
 for(size_t i=0;i<files.size();++i){const std::string&path=files[i].path;
  if(fs.has(path)){std::string data=fs.read(path);fs.put("update-backup/"+path,data);backup+=path+"\t"+num((U64)data.size())+"\t"+sha256(data)+"\n";}
  else backup+=path+"\t0\t-\n";
 }
 fs.put("update-backup/manifest.txt",backup);
 std::string backupVersion;std::vector<UpdateFile>saved=updateManifest(fs.read("update-backup/manifest.txt"),backupVersion,true);
 for(size_t i=0;i<saved.size();++i)if(saved[i].digest!="-")checkedUpdateFile(fs,"update-backup/",saved[i]);
 fs.put("update-stage/transaction.txt","INSTALLING\n");
 try{
  for(size_t i=0;i<files.size();++i){fs.put(files[i].path,checkedUpdateFile(fs,"update-stage/",files[i]));checkedUpdateFile(fs,"",files[i]);}
  fs.remove("update-stage/transaction.txt");
 }catch(...){try{restoreUpdate(fs);}catch(...){throw std::runtime_error("Update recovery is incomplete. Run install.xex again to restore the backup.");}throw std::runtime_error("Installation failed. Your previous version was restored.");}
}
}
#endif
