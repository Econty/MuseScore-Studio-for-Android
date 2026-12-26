#include "android_documents.h"
#include "linux_ui/platform.h"
#include "windows_compat.h"
#include "global/types/string.h"
#include <shobjidl.h>
#include <shlobj.h>
#include <commdlg.h>
#include <array>
#include <fstream>
#include <optional>
#include <vector>
#include <filesystem>
namespace muse::android {
namespace {
std::optional<std::string> selectPath(DocumentPicker picker,std::u16string_view title) {
 HRESULT co=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(FAILED(co)&&co!=RPC_E_CHANGED_MODE)return {};
 IFileDialog* dialog=nullptr;
 HRESULT hr=picker==DocumentPicker::Create?
 CoCreateInstance(CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_IFileDialog,reinterpret_cast<void**>(&dialog)):
 CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_IFileDialog,reinterpret_cast<void**>(&dialog));
 std::optional<std::string> result;
 if(SUCCEEDED(hr)){
  DWORD options=0;dialog->GetOptions(&options);
  options|=FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR;
  if(picker==DocumentPicker::Folder)options|=FOS_PICKFOLDERS;else if(picker==DocumentPicker::Create)options|=FOS_OVERWRITEPROMPT;else options|=FOS_FILEMUSTEXIST;
  dialog->SetOptions(options);
  if(picker==DocumentPicker::Create&&!title.empty())dialog->SetFileName(std::wstring(title.begin(),title.end()).c_str());
  hr=dialog->Show(GetActiveWindow());
  if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED)) result=std::string();
  else if(SUCCEEDED(hr)){
   IShellItem* item=nullptr;
   if(SUCCEEDED(dialog->GetResult(&item))){
    PWSTR file=nullptr;
    if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&file))){
     try {result=std::filesystem::path(file).string();}catch(...){}
     CoTaskMemFree(file);
    }
    item->Release();
   }
  }
  dialog->Release();
 }
 if(SUCCEEDED(co))CoUninitialize();
 return result;
}
bool writeAll(int fd,const uint8_t* data,size_t n){
 while(n){int got=_write(fd,data,unsigned(std::min<size_t>(n,65536)));if(got<=0)return false;data+=got;n-=got;}return true;
}
template<class Writer> bool writeDocument(const std::filesystem::path& path,Writer writer){
 auto parent=path.parent_path();if(parent.empty())parent=L".";
 wchar_t temp[MAX_PATH];
 if(!GetTempFileNameW(parent.c_str(),L"mus",0,temp))return false;
 int fd=_wopen(temp,_O_RDWR|_O_BINARY|_O_NOINHERIT);
 if(fd<0){DeleteFileW(temp);return false;}
 bool ok=writer(fd)&&_commit(fd)==0;
 ok=_close(fd)==0&&ok;
 if(ok&&MoveFileExW(temp,path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
 DeleteFileW(temp);return false;
}
bool matches(const std::filesystem::path& path,const ByteArray& expected){
 std::error_code ec;
 if(!std::filesystem::is_regular_file(path,ec)||std::filesystem::file_size(path,ec)!=expected.size()||ec)return false;
 std::ifstream file(path,std::ios::binary);
 std::array<char,65536> buf{};
 size_t offset=0;
 while(offset<expected.size()){
  auto n=std::min(buf.size(),expected.size()-offset);file.read(buf.data(),n);
  if(size_t(file.gcount())!=n||std::memcmp(buf.data(),expected.constData()+offset,n)!=0)return false;
  offset+=n;
 }
 return true;
}
}
jobject contentResolver(JNIEnv*,jobject){return nullptr;}
jobject parseDocumentUri(JNIEnv*,const std::string&){return nullptr;}
int openDocumentFd(JNIEnv*,jobject,jobject,const char*){return -1;}
bool showDocumentPicker(ANativeActivity*,DocumentPicker picker,int request,const char*,std::u16string_view title){
 auto selected=selectPath(picker,title);if(!selected)return false;linux_ui::documentChosen(request,*selected);return true;
}
std::string documentResultUri(JNIEnv*,jobject data){return data?*reinterpret_cast<const std::string*>(data):std::string();}
bool replaceDocument(ANativeActivity*,const std::string& uri,const ByteArray& bytes,const ByteArray& original){
 std::filesystem::path path(uri);if(bytes.empty()||!matches(path,original))return false;
 return writeDocument(path,[&](int fd){return writeAll(fd,bytes.constData(),bytes.size())&&matches(path,original);});
}
bool saveDocument(ANativeActivity*,const DocumentDestination& destination,const ByteArray& bytes,const char*,const char* filename){
 if(bytes.empty()||destination.uri.empty()||(destination.folder&&!filename))return false;
 auto path=destination.folder?std::filesystem::path(destination.uri)/filename:std::filesystem::path(destination.uri);
 return writeDocument(path,[&](int fd){return writeAll(fd,bytes.constData(),bytes.size());});
}
bool copyDocument(JNIEnv*,jobject,const DocumentDestination& destination,int source,const std::atomic_bool* cancelled){
 if(destination.folder||destination.uri.empty()||_lseeki64(source,0,SEEK_SET)<0)return false;
 return writeDocument(destination.uri,[&](int fd){std::array<uint8_t,65536> bytes;while(!cancelled||!*cancelled){int n=_read(source,bytes.data(),unsigned(bytes.size()));if(n<=0)return n==0;if(!writeAll(fd,bytes.data(),n))return false;}return false;});
}
void discardDocument(JNIEnv*,jobject,const DocumentDestination&){}
int createTemporaryDocument(const std::string& directory){
 wchar_t temp[MAX_PATH];if(!GetTempFileNameW(std::filesystem::path(directory).c_str(),L"mus",0,temp))return -1;
 int fd=_wopen(temp,_O_RDWR|_O_BINARY|_O_TEMPORARY|_O_NOINHERIT);if(fd<0)DeleteFileW(temp);return fd;
}
}
