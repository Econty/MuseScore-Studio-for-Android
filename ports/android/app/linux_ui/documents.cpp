// SPDX-License-Identifier: GPL-3.0-only
#include "android_documents.h"
#include "document_guard.h"
#include "platform.h"

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <fcntl.h>
#include <optional>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <sys/stat.h>
#include <vector>

#include "global/types/string.h"

extern char** environ;

namespace muse::android {
namespace {
std::optional<std::string> selectPath(DocumentPicker picker, std::u16string_view title)
{
    std::vector<std::string> arguments { "zenity", "--file-selection" };
    if (picker == DocumentPicker::Create) {
        arguments.emplace_back("--save");
        arguments.emplace_back("--confirm-overwrite");
        arguments.emplace_back("--filename=" + String(std::u16string(title).c_str()).toStdString());
    } else if (picker == DocumentPicker::Folder) {
        arguments.emplace_back("--directory");
    }
    std::vector<char*> argv;
    for (auto& argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);

    int stream[2];
    if (pipe2(stream, O_CLOEXEC) < 0) {
        return {};
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, stream[1], STDOUT_FILENO);
    pid_t child = 0;
    const int launched = posix_spawnp(&child, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(stream[1]);

    std::string selected;
    std::array<char, 4096> buffer;
    while (launched == 0) {
        const auto count = read(stream[0], buffer.data(), buffer.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            break;
        }
        selected.append(buffer.data(), count);
    }
    close(stream[0]);
    int status = 0;
    if (launched != 0) {
        return {};
    }
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited != child || !WIFEXITED(status) || WEXITSTATUS(status) > 1) {
        return {};
    }
    if (WEXITSTATUS(status) == 1) {
        return std::string();
    }
    if (selected.ends_with('\n')) {
        selected.pop_back();
    }
    return selected;
}

bool writeAll(int fd, const uint8_t* data, size_t size)
{
    while (size) {
        const auto count = write(fd, data, size);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        data += count;
        size -= count;
    }
    return true;
}

template<typename Writer>
bool writeDocument(const std::filesystem::path& path, Writer writer, bool unique = false)
{
    std::string temporary = (path.parent_path() / ".musescore-save-XXXXXX").string();
    const int fd = mkstemp(temporary.data());
    if (fd < 0) {
        return false;
    }
    const bool written = writer(fd);
    const int closed = close(fd);
    if (written && closed == 0) {
        if (!unique && rename(temporary.c_str(), path.c_str()) == 0) return true;
        if (unique) {
            // Folder exports never replace an existing document, even across a race.
            // A same-directory hard link publishes the complete temporary file atomically.
            for (unsigned attempt = 0; attempt < 10000; ++attempt) {
                const auto candidate = attempt == 0 ? path : path.parent_path() /
                    (path.stem().string() + " (" + std::to_string(attempt) + ")" + path.extension().string());
                if (link(temporary.c_str(), candidate.c_str()) == 0) {
                    unlink(temporary.c_str());
                    return true;
                }
                if (errno != EEXIST) break;
            }
        }
    }
    unlink(temporary.c_str());
    return false;
}
}

jobject contentResolver(JNIEnv*, jobject) { return nullptr; }
jobject parseDocumentUri(JNIEnv*, const std::string&) { return nullptr; }
int openDocumentFd(JNIEnv*, jobject, jobject, const char*) { return -1; }

bool showDocumentPicker(ANativeActivity*, DocumentPicker picker, int request, const char*, std::u16string_view title)
{
    const auto selected = selectPath(picker, title);
    if (!selected) {
        return false;
    }
    linux_ui::documentChosen(request, *selected);
    return true;
}

std::string documentResultUri(JNIEnv*, jobject data)
{
    return data ? *reinterpret_cast<const std::string*>(data) : std::string();
}

bool replaceDocument(ANativeActivity*, const std::string& uri, const ByteArray& bytes, const ByteArray& original)
{
    struct stat info {};
    if (bytes.empty() || lstat(uri.c_str(), &info) != 0 || !S_ISREG(info.st_mode)
        || access(uri.c_str(), W_OK) != 0 || info.st_size != static_cast<off_t>(original.size())) {
        return false;
    }
    return writeDocument(uri, [&](int fd) {
        if (!writeAll(fd, bytes.constData(), bytes.size()) || fchmod(fd, info.st_mode & 0777) || fsync(fd)) {
            return false;
        }
        const int current = open(uri.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (current < 0) {
            return false;
        }
        struct stat latest {};
        const bool unchanged = !fstat(current, &latest) && latest.st_dev == info.st_dev
                               && latest.st_ino == info.st_ino && matchesDocument(current, original);
        return close(current) == 0 && unchanged;
    });
}

bool saveDocument(ANativeActivity*, const DocumentDestination& destination, const ByteArray& bytes, const char*, const char* filename)
{
    if (bytes.empty() || destination.uri.empty() || (destination.folder && !filename)) {
        return false;
    }
    const auto path = destination.folder ? std::filesystem::path(destination.uri) / filename : std::filesystem::path(destination.uri);
    return writeDocument(path, [&](int fd) { return writeAll(fd, bytes.constData(), bytes.size()); });
}

bool copyDocument(JNIEnv*, jobject, const DocumentDestination& destination, int source, const std::atomic_bool* cancelled,
                  const char*, const char* filename)
{
    if ((destination.folder && !filename) || destination.uri.empty() || lseek(source, 0, SEEK_SET) < 0) {
        return false;
    }
    const auto path = destination.folder ? std::filesystem::path(destination.uri) / filename : std::filesystem::path(destination.uri);
    return writeDocument(path, [&](int fd) {
        std::array<uint8_t, 65536> bytes;
        while (!cancelled || !*cancelled) {
            const auto count = read(source, bytes.data(), bytes.size());
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count <= 0) {
                return count == 0;
            }
            if (!writeAll(fd, bytes.data(), count)) {
                return false;
            }
        }
        return false;
    }, destination.folder);
}

void discardDocument(JNIEnv*, jobject, const DocumentDestination&) {}

int createTemporaryDocument(const std::string& directory)
{
    std::string file = (std::filesystem::path(directory) / ".musescore-export-XXXXXX").string();
    const int fd = mkstemp(file.data());
    if (fd >= 0) {
        unlink(file.c_str());
    }
    return fd;
}
static std::optional<std::filesystem::path> exportFolderOpener()
{
    const char* display=std::getenv("DISPLAY");
    const char* wayland=std::getenv("WAYLAND_DISPLAY");
    if((!display||!*display)&&(!wayland||!*wayland))return {};
    const char* path=std::getenv("PATH");
    if(!path)return {};
    std::string_view dirs(path);
    while(!dirs.empty()) {
        const auto sep=dirs.find(':');
        const auto dir=dirs.substr(0,sep);
        if(!dir.empty()&&dir.front()=='/') {
            const auto opener=std::filesystem::path(dir)/"xdg-open";
            std::error_code ec;
            if(std::filesystem::is_regular_file(opener,ec)&&!ec&&::access(opener.c_str(),X_OK)==0)return opener;
        }
        if(sep==dirs.npos)break;
        dirs.remove_prefix(sep+1);
    }
    return {};
}

bool canRevealExportFolder() { return exportFolderOpener().has_value(); }

bool revealExportFolder(const DocumentDestination& destination)
{
    const auto opener=exportFolderOpener();
    if(!opener||destination.uri.empty())return false;
    std::error_code ec;
    auto directory=std::filesystem::path(destination.uri);
    if(!destination.folder)directory=directory.parent_path();
    if(directory.empty()||!directory.is_absolute()||!std::filesystem::is_directory(directory,ec)||ec)return false;
    std::string argument=directory.string();
    auto program=opener->string();
    char* argv[]={program.data(),argument.data(),nullptr};
    pid_t pid{};
    if(posix_spawn(&pid,program.c_str(),nullptr,nullptr,argv,environ)!=0)return false;
    // Reap the ordinary desktop opener without waiting on the UI thread;
    // no shell parsing and no shared state used by this detached waiter.
    try {
        std::thread([pid]{
            int status;
            while(waitpid(pid,&status,0)<0&&errno==EINTR){}
        }).detach();
    }catch(...) {
        // If resource allocation fails, reap any already-exited child.
        int status;waitpid(pid,&status,WNOHANG);
    }
    return true;
}

}
