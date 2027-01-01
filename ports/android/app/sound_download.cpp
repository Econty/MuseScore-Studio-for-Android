// SPDX-License-Identifier: GPL-3.0-only
#include "sound_download.h"
#include "lesson_cover_cache.h"
#include "gles_image_provider.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#ifdef MUSE_LINUX_UI
#include "lesson_cover_linux.h"
#include <curl/curl.h>
#include <openssl/evp.h>
#include <strings.h>
#endif

namespace muse::android {
namespace {
constexpr jint timeoutMillis = 8000;
constexpr jint bufferSize = 128 * 1024;
constexpr size_t concurrentPacks = 4;
constexpr size_t concurrentCovers = 4;
using Status = SoundDownload::Status;
using namespace std::chrono_literals;

bool failed(JNIEnv* env)
{
    if (!env->ExceptionCheck()) {
        return false;
    }
    env->ExceptionClear();
    return true;
}

struct LocalFrame {
    JNIEnv* env;
    bool valid = env->PushLocalFrame(32) == 0;
    ~LocalFrame()
    {
        failed(env);
        if (valid) {
            env->PopLocalFrame(nullptr);
        }
    }
};

struct HttpsTransfer {
    JNIEnv* env;
    jobject connection = nullptr;
    jobject input = nullptr;
    jmethodID disconnect = nullptr;
    jmethodID close = nullptr;

    ~HttpsTransfer()
    {
        failed(env);
        if (input && close) {
            env->CallVoidMethod(input, close);
            failed(env);
        }
        if (connection && disconnect) {
            env->CallVoidMethod(connection, disconnect);
            failed(env);
        }
    }
};

using packageTransfer::File;

TransferResult receive(JNIEnv* env, const std::string& url, const File& file, uint64_t offset, uint64_t size,
                       const std::atomic<bool>& cancelled, std::atomic<uint64_t>& received, auto notify, std::vector<uint8_t>* cover = nullptr)
{
    const LocalFrame frame { env };
    if (!frame.valid) {
        return TransferResult::Unavailable;
    }
    HttpsTransfer transfer { env };
    const auto urlClass = env->FindClass("java/net/URL");
    const auto connectionClass = env->FindClass("javax/net/ssl/HttpsURLConnection");
    const auto streamClass = env->FindClass("java/io/InputStream");
    if (failed(env) || !urlClass || !connectionClass || !streamClass) {
        return TransferResult::Unavailable;
    }

    const auto create = env->GetMethodID(urlClass, "<init>", "(Ljava/lang/String;)V");
    const auto open = env->GetMethodID(urlClass, "openConnection", "()Ljava/net/URLConnection;");
    const auto redirects = env->GetMethodID(connectionClass, "setInstanceFollowRedirects", "(Z)V");
    const auto connectTimeout = env->GetMethodID(connectionClass, "setConnectTimeout", "(I)V");
    const auto readTimeout = env->GetMethodID(connectionClass, "setReadTimeout", "(I)V");
    const auto setHeader = env->GetMethodID(connectionClass, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V");
    const auto getHeader = env->GetMethodID(connectionClass, "getHeaderField", "(Ljava/lang/String;)Ljava/lang/String;");
    const auto response = env->GetMethodID(connectionClass, "getResponseCode", "()I");
    const auto input = env->GetMethodID(connectionClass, "getInputStream", "()Ljava/io/InputStream;");
    transfer.disconnect = env->GetMethodID(connectionClass, "disconnect", "()V");
    transfer.close = env->GetMethodID(streamClass, "close", "()V");
    const auto read = env->GetMethodID(streamClass, "read", "([B)I");
    if (failed(env)) {
        return TransferResult::Unavailable;
    }

    const auto urlString = env->NewStringUTF(url.c_str());
    if (failed(env) || !urlString) {
        return TransferResult::Unavailable;
    }
    const auto address = env->NewObject(urlClass, create, urlString);
    if (failed(env) || !address) {
        return TransferResult::Unavailable;
    }
    transfer.connection = env->CallObjectMethod(address, open);
    if (failed(env) || !transfer.connection) {
        return TransferResult::Retry;
    }
    env->CallVoidMethod(transfer.connection, redirects, JNI_FALSE);
    env->CallVoidMethod(transfer.connection, connectTimeout, timeoutMillis);
    env->CallVoidMethod(transfer.connection, readTimeout, timeoutMillis);
    const auto encoding = env->NewStringUTF("Accept-Encoding");
    const auto identity = env->NewStringUTF("identity");
    if (failed(env) || !encoding || !identity) {
        return TransferResult::Unavailable;
    }
    env->CallVoidMethod(transfer.connection, setHeader, encoding, identity);
    if (offset) {
        const auto range = env->NewStringUTF("Range");
        const auto value = env->NewStringUTF(("bytes=" + std::to_string(offset) + '-' + std::to_string(size - 1)).c_str());
        if (failed(env) || !range || !value) {
            return TransferResult::Unavailable;
        }
        env->CallVoidMethod(transfer.connection, setHeader, range, value);
    }
    if (failed(env)) {
        return TransferResult::Unavailable;
    }
    const jint code = env->CallIntMethod(transfer.connection, response);
    if (failed(env) || code < 0 || code == 403 || code == 408 || code == 429 || code >= 500) {
        return TransferResult::Retry;
    }
    if (code == 206) {
        const auto key = env->NewStringUTF("Content-Range");
        if (failed(env) || !key) {
            return TransferResult::Unavailable;
        }
        const auto header = static_cast<jstring>(env->CallObjectMethod(transfer.connection, getHeader, key));
        if (failed(env) || !header) {
            return TransferResult::Unavailable;
        }
        const char* value = env->GetStringUTFChars(header, nullptr);
        const auto expected = "bytes " + std::to_string(offset) + '-' + std::to_string(size - 1) + '/' + std::to_string(size);
        const bool valid = value && expected == value;
        if (value) {
            env->ReleaseStringUTFChars(header, value);
        }
        if (!valid) {
            return TransferResult::Unavailable;
        }
    } else if (code == 200 && offset) {
        return TransferResult::Restart;
    } else if (code != 200) {
        return TransferResult::Unavailable;
    }

    transfer.input = env->CallObjectMethod(transfer.connection, input);
    if (failed(env) || !transfer.input) {
        return TransferResult::Retry;
    }
    const auto javaBuffer = env->NewByteArray(bufferSize);
    if (failed(env) || !javaBuffer) {
        return TransferResult::Unavailable;
    }
    std::array<jbyte, bufferSize> buffer;
    auto lastUpdate = std::chrono::steady_clock::now();
    notify(true);
    while (offset < size && !cancelled) {
        const int count = env->CallIntMethod(transfer.input, read, javaBuffer);
        if (cover && count == -1 && !failed(env) && !cover->empty()) {
            return TransferResult::Complete;
        }
        if (failed(env) || count <= 0) {
            return TransferResult::Retry;
        }
        if (count > bufferSize || static_cast<uint64_t>(count) > size - offset) {
            return TransferResult::Unavailable;
        }
        env->GetByteArrayRegion(javaBuffer, 0, count, buffer.data());
        if (failed(env)) {
            return TransferResult::Unavailable;
        }
        if (cover) {
            cover->insert(cover->end(), buffer.data(), buffer.data() + count);
            offset += count;
            continue;
        }
        for (int position = 0; position < count;) {
            const auto written = ::write(file.fd, buffer.data() + position, count - position);
            if (written < 0 && errno == EINTR) {
                continue;
            }
            if (written <= 0) {
                return TransferResult::StorageError;
            }
            position += written;
            offset += written;
            received += written;
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - lastUpdate >= 100ms) {
            notify(true);
            lastUpdate = now;
        }
    }
    return cancelled ? TransferResult::Cancelled : TransferResult::Complete;
}

bool hashMatches(JNIEnv* env, const File& file, std::string_view expected)
{
    const LocalFrame frame { env };
    if (!frame.valid || ::lseek(file.fd, 0, SEEK_SET) < 0) {
        return false;
    }
    const auto type = env->FindClass("java/security/MessageDigest");
    if (failed(env) || !type) {
        return false;
    }
    const auto instance = env->GetStaticMethodID(type, "getInstance", "(Ljava/lang/String;)Ljava/security/MessageDigest;");
    const auto update = env->GetMethodID(type, "update", "([BII)V");
    const auto digest = env->GetMethodID(type, "digest", "()[B");
    const auto algorithm = env->NewStringUTF("SHA-256");
    if (failed(env) || !algorithm) {
        return false;
    }
    const auto hash = env->CallStaticObjectMethod(type, instance, algorithm);
    const auto block = env->NewByteArray(bufferSize);
    if (failed(env) || !hash || !block) {
        return false;
    }
    std::array<jbyte, bufferSize> buffer;
    for (;;) {
        const auto count = ::read(file.fd, buffer.data(), buffer.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            return false;
        }
        if (!count) {
            break;
        }
        env->SetByteArrayRegion(block, 0, count, buffer.data());
        if (failed(env)) {
            return false;
        }
        env->CallVoidMethod(hash, update, block, 0, static_cast<jint>(count));
        if (failed(env)) {
            return false;
        }
    }
    const auto bytes = static_cast<jbyteArray>(env->CallObjectMethod(hash, digest));
    if (failed(env) || !bytes || env->GetArrayLength(bytes) != 32) {
        return false;
    }
    std::array<jbyte, 32> result;
    env->GetByteArrayRegion(bytes, 0, result.size(), result.data());
    if (failed(env)) {
        return false;
    }
    constexpr char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < result.size(); ++i) {
        const auto byte = static_cast<uint8_t>(result[i]);
        if (expected[2 * i] != digits[byte >> 4] || expected[2 * i + 1] != digits[byte & 15]) {
            return false;
        }
    }
    return true;
}
#ifdef MUSE_LINUX_UI
// Host runner uses its own trusted TLS store; never disables certificate or
// hostname verification. Body writes are allowed only after the status/range
// has been verified, including when the server ignores Range.
TransferResult receiveLinux(const std::string& url,const File& file,uint64_t offset,uint64_t size,
                            const std::atomic<bool>& cancelled,std::atomic<uint64_t>& received,auto notify)
{
    static const auto initialized=curl_global_init(CURL_GLOBAL_DEFAULT);
    if(initialized!=CURLE_OK)return TransferResult::Unavailable;
    auto* raw=curl_easy_init();
    if(!raw)return TransferResult::Unavailable;
    const std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(raw,curl_easy_cleanup);
    struct State {
        CURL* curl;
        int fd;
        uint64_t offset,size;
        const std::atomic<bool>& cancelled;
        std::atomic<uint64_t>& received;
        std::string expected;
        bool resumed;
        bool rangeOK=false,storageError=false,invalidBody=false;
    } state{raw,file.fd,offset,size,cancelled,received,
        "bytes "+std::to_string(offset)+"-"+std::to_string(size-1)+"/"+std::to_string(size),offset!=0};
    curl_easy_setopt(raw,CURLOPT_URL,url.c_str());
    curl_easy_setopt(raw,CURLOPT_FOLLOWLOCATION,0L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(raw,CURLOPT_PROTOCOLS_STR,"https");
#else
    curl_easy_setopt(raw,CURLOPT_PROTOCOLS,long(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(raw,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(raw,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(raw,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(raw,CURLOPT_CONNECTTIMEOUT_MS,long(timeoutMillis));
    curl_easy_setopt(raw,CURLOPT_LOW_SPEED_LIMIT,1L);
    curl_easy_setopt(raw,CURLOPT_LOW_SPEED_TIME,8L);
    curl_easy_setopt(raw,CURLOPT_ACCEPT_ENCODING,"identity");
    curl_easy_setopt(raw,CURLOPT_HTTP_CONTENT_DECODING,0L);
    curl_easy_setopt(raw,CURLOPT_MAXFILESIZE_LARGE,curl_off_t(size-offset));
    const auto range=std::to_string(offset)+"-"+std::to_string(size-1);
    if(offset)curl_easy_setopt(raw,CURLOPT_RANGE,range.c_str());
    curl_easy_setopt(raw,CURLOPT_HEADERDATA,&state);
    curl_easy_setopt(raw,CURLOPT_HEADERFUNCTION,+[](char* data,size_t unit,size_t count,void* user)->size_t{
        auto& s=*static_cast<State*>(user);
        const auto length=unit*count;
        std::string_view line(data,length);
        if(line.starts_with("HTTP/"))s.rangeOK=false;
        constexpr char header[]="Content-Range:";
        if(length>=sizeof(header)-1&&strncasecmp(data,header,sizeof(header)-1)==0) {
            line.remove_prefix(sizeof(header)-1);
            while(!line.empty()&&(line.front()==' '||line.front()=='\t'))line.remove_prefix(1);
            while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'||line.back()==' '||line.back()=='\t'))line.remove_suffix(1);
            s.rangeOK=line==s.expected;
        }
        return length;
    });
    curl_easy_setopt(raw,CURLOPT_WRITEDATA,&state);
    curl_easy_setopt(raw,CURLOPT_WRITEFUNCTION,+[](char* data,size_t unit,size_t count,void* user)->size_t{
        auto& s=*static_cast<State*>(user);
        if(s.cancelled)return 0;
        long code=0;curl_easy_getinfo(s.curl,CURLINFO_RESPONSE_CODE,&code);
        const size_t length=unit*count;
        if(!((code==200&&!s.resumed)||
             (code==206&&s.rangeOK))||length>s.size-s.offset) {
            s.invalidBody=true;return 0;
        }
        for(size_t n=0;n<length;) {
            auto written=::write(s.fd,data+n,length-n);
            if(written<0&&errno==EINTR)continue;
            if(written<=0){s.storageError=true;return 0;}
            n+=size_t(written);s.offset+=uint64_t(written);s.received+=uint64_t(written);
        }
        return length;
    });
    // Progress callback doubles as cancellation/readiness wake-up even on
    // stalled responses. Throttle UI notifications to one per 100 ms.
    struct Pulse {
        State* state;
        decltype(notify)* callback;
        std::chrono::steady_clock::time_point last;
    } pulse{&state,&notify,std::chrono::steady_clock::now()};
    curl_easy_setopt(raw,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(raw,CURLOPT_XFERINFODATA,&pulse);
    curl_easy_setopt(raw,CURLOPT_XFERINFOFUNCTION,+[](void* user,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int {
        auto& p=*static_cast<Pulse*>(user);
        if(p.state->cancelled)return 1;
        const auto now=std::chrono::steady_clock::now();
        if(now-p.last>=100ms){(*p.callback)(true);p.last=now;}
        return 0;
    });
    const auto result=curl_easy_perform(raw);
    long code=0;curl_easy_getinfo(raw,CURLINFO_RESPONSE_CODE,&code);
    if(cancelled)return TransferResult::Cancelled;
    if(state.storageError)return TransferResult::StorageError;
    if(offset&&code==200)return TransferResult::Restart;
    if(code==403||code==408||code==429||code>=500||code==0)return TransferResult::Retry;
    if(state.invalidBody||(code!=200&&code!=206)||(code==206&&!state.rangeOK))return TransferResult::Unavailable;
    if(result==CURLE_OK&&state.offset==size)return TransferResult::Complete;
    return TransferResult::Retry;
}

bool hashMatchesLinux(const File& file,std::string_view expected)
{
    if(::lseek(file.fd,0,SEEK_SET)<0||expected.size()!=64)return false;
    const std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    if(!context||EVP_DigestInit_ex(context.get(),EVP_sha256(),nullptr)!=1)return false;
    std::array<uint8_t,128*1024> data;
    for(;;) {
        auto n=::read(file.fd,data.data(),data.size());
        if(n<0&&errno==EINTR)continue;
        if(n<0)return false;
        if(!n)break;
        if(EVP_DigestUpdate(context.get(),data.data(),size_t(n))!=1)return false;
    }
    std::array<unsigned char,EVP_MAX_MD_SIZE> digest{};
    unsigned size=0;
    if(EVP_DigestFinal_ex(context.get(),digest.data(),&size)!=1||size!=32)return false;
    constexpr char hex[]="0123456789abcdef";
    for(size_t i=0;i<size;++i)
        if(expected[i*2]!=hex[digest[i]>>4]||expected[i*2+1]!=hex[digest[i]&15])return false;
    return true;
}
#endif

}

LessonCovers::Images LessonCovers::take()
{
    std::lock_guard lock(m_mutex);
    Images images;
    images.swap(m_images);
    return images;
}

std::shared_ptr<LessonCovers> LessonCovers::start(JavaVM* vm, std::vector<std::string> ids, int frameFd, std::filesystem::path cache)
{
    auto result = std::make_shared<LessonCovers>();
    const int fd = frameFd < 0 ? -1 : fcntl(frameFd, F_DUPFD_CLOEXEC, 0);
    try {
        std::thread([vm, fd, owner = std::weak_ptr(result), ids = std::move(ids), cache = std::move(cache)] {
            const File notification { fd };
            const auto wake = [&] {
                const uint64_t one = 1;
                if (fd >= 0) { const auto written = ::write(fd, &one, sizeof(one)); (void)written; }
            };
            const auto finish = [&] {
                if (auto target = owner.lock()) { target->m_finished = true; wake(); }
            };
            const auto validImage = [](const std::vector<uint8_t>& bytes) {
                if (!lessonCover::validJpeg(bytes)) return false;
                const ByteArray data(bytes.data(),bytes.size());
                const auto image = decodeRasterImage(data,640);
                return !image.rgba.empty() && image.size.width()>0 && image.size.width()<=640
                       && image.size.height()>0 && image.size.height()<=360;
            };
            const auto deliver = [&](size_t index, std::vector<uint8_t> bytes) {
                if (auto target = owner.lock()) {
                    std::lock_guard lock(target->m_mutex);
                    target->m_images.insert_or_assign(int(index),std::move(bytes));
                    wake();
                }
            };
#ifndef MUSE_LINUX_UI
            struct VmAttachment {
                JavaVM* vm;
                bool attached=false;
                ~VmAttachment(){if(attached)vm->DetachCurrentThread();}
            };
#endif
            try {
            // Deliver ALL cached images first, even if the connection is
            // offline or blocked. Disk reads and image validation stay off UI.
            std::vector<size_t> missing;
            for (size_t i=0;i<ids.size()&&!owner.expired();++i) {
                if (!lessonCover::validId(ids[i])) continue;
                auto bytes=lessonCover::read(cache,ids[i]);
                if (validImage(bytes)) deliver(i,std::move(bytes));
                else missing.push_back(i);
            }
            if (missing.empty() || owner.expired()) { finish(); return; }
#ifndef MUSE_LINUX_UI
            if (!vm) { finish(); return; }
#endif
            // Cache hits have all been delivered. Bound HTTPS concurrency to
            // four small JPEGs so slow individual requests cannot leave an
            // entire first row blank. Every JNI lane attaches its own context.
            std::atomic<size_t> next{0}, preferredOrigin{0};
            std::atomic<int> consecutiveFailures{0};
            const auto cancelledCover=[&]{ return owner.expired(); };
            const auto downloadLane=[&] {
                try {
#ifndef MUSE_LINUX_UI
                    VmAttachment attachment{vm};
                    JNIEnv* env=nullptr;
                    if(vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return;
                    attachment.attached=true;
                    std::atomic<bool> cancelled=false;
                    std::atomic<uint64_t> received=0;
#endif
                    const auto fetch=[&](const std::string& url,std::vector<uint8_t>& bytes) {
#ifdef MUSE_LINUX_UI
                        return lessonCover::fetchLinux(url,bytes,cancelledCover);
#else
                        const auto status=receive(env,url,File { -1 },0,lessonCover::maxBytes,
                                                  cancelled,received,[](bool) {},&bytes);
                        using Result=lessonCover::FetchResult;
                        return status==TransferResult::Complete ? Result::Complete
                               : status==TransferResult::Retry ? Result::Retry
                               : status==TransferResult::Cancelled ? Result::Cancelled
                               : Result::Unavailable;
#endif
                    };
                    while(!cancelledCover() && consecutiveFailures.load()<3) {
                        const size_t job=next.fetch_add(1);
                        if(job>=missing.size())break;
                        const size_t i=missing[job];
                        size_t preferred=preferredOrigin.load();
                        std::vector<uint8_t> bytes;
                        const auto result=lessonCover::fetchFromOfficialOrigins(ids[i],preferred,bytes,fetch,validImage,cancelledCover);
                        if(result==lessonCover::CoverResult::Cancelled)break;
                        if(result!=lessonCover::CoverResult::Loaded) {
                            if(result==lessonCover::CoverResult::Retry)++consecutiveFailures;
                            else consecutiveFailures=0;
                            continue;
                        }
                        consecutiveFailures=0;
                        preferredOrigin=preferred;
                        (void)lessonCover::write(cache,ids[i],bytes);
                        deliver(i,std::move(bytes));
                    }
                } catch (...) {
                    // An optional thumbnail lane cannot take down the editor.
                }
            };
            std::array<std::thread,concurrentCovers-1> lanes;
            for(size_t i=0;i<lanes.size() && i+1<missing.size();++i) {
                try { lanes[i]=std::thread(downloadLane); }
                catch (...) { break; } // fewer threads still make progress
            }
            downloadLane();
            for(auto& lane:lanes)if(lane.joinable())lane.join();
            } catch (...) {
                // Preview loading is optional and cannot take down the editor.
            }
            finish();
        }).detach();
    } catch (const std::system_error&) {
        if (fd >= 0) ::close(fd);
        result->m_finished=true;
    }
    return result;
}

PackageDownload::PackageDownload(int frameFd) : m_frameFd(frameFd >= 0 ? fcntl(frameFd, F_DUPFD_CLOEXEC, 0) : -1) {}
PackageDownload::~PackageDownload()
{
    if(m_frameFd>=0)::close(m_frameFd);
}

std::shared_ptr<PackageDownload> PackageDownload::start(JavaVM* vm,std::filesystem::path cache,std::vector<size_t> packs,int frameFd)
{
    std::vector<PackageId> ids;
    for(auto pack:packs)ids.push_back({PackageKind::Sound,pack});
    // The legacy argument always refers to appRoot/sounds/ms-basic-1.
    return start(vm,cache.parent_path().parent_path(),std::move(ids),frameFd);
}

std::shared_ptr<PackageDownload> PackageDownload::start(JavaVM* vm,std::filesystem::path root,std::vector<PackageId> packs,int frameFd)
{
    auto job=std::shared_ptr<PackageDownload>(new PackageDownload(frameFd));
    try {
        auto selection=packageSelection(packs);
        if(!selection){job->m_status=Status::IntegrityError;return job;}
        for(auto id:selection->items) {
            const auto spec=*packageSpec(id);
            auto item=std::make_unique<Item>(spec);
            // Measure saved partials before publishing the new job so the
            // first queued snapshot after Resume is accurate for every row.
            // No contents are trusted until install verifies SHA and schema.
            const auto path=packagePath(root,id);
            if(!path.empty()&&(id.kind!=PackageKind::Vst3||packageTransfer::vst3Directories(path,spec,false))) {
                const auto partial=path.string()+'.'+std::string(spec.sha256)+".part";
                const packageTransfer::File file(::open(partial.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
                uint64_t bytes=0;
                if(packageTransfer::regularSize(file,bytes)&&bytes<=spec.bytes)item->received=bytes;
            }
            job->m_items.push_back(std::move(item));
        }
        std::stable_sort(job->m_items.begin(),job->m_items.end(),[](const auto& a,const auto& b){return a->bytes>b->bytes;});
        std::thread([job,vm,root=std::move(root)] {
            Status outcome=Status::StorageError;
            try {outcome=job->run(vm,root);}catch(...){}
            for(auto& item:job->m_items)if(item->phase==PackagePhase::Queued) {
                item->result=Status::Cancelled;
                item->phase=PackagePhase::Paused;
            }
            job->m_status=outcome;
            job->notifyFrame();
        }).detach();
    }catch(...){job->m_status=Status::NetworkError;}
    return job;
}

bool PackageDownload::reconnecting() const
{
    for(const auto& item:m_items)if(item->phase==PackagePhase::Waiting)return true;
    return false;
}
uint64_t PackageDownload::received() const
{
    uint64_t result=0;
    for(const auto& item:m_items)result+=std::min(item->bytes,item->received.load());
    return result;
}
std::vector<PackageProgress> PackageDownload::snapshots() const
{
    std::vector<PackageProgress> result;
    for(const auto& item:m_items)result.push_back({item->id,item->bytes,std::min(item->bytes,item->received.load()),item->phase.load(),item->result.load()});
    return result;
}
void PackageDownload::notifyFrame() const
{
    if(m_frameFd>=0){const uint64_t value=1;const auto n=::write(m_frameFd,&value,sizeof(value));(void)n;}
}

PackageStatus PackageDownload::run(JavaVM* vm,const std::filesystem::path& root)
{
#ifndef MUSE_LINUX_UI
    if(!vm)return Status::NetworkError;
#endif
    std::atomic<size_t> next=0;
    std::atomic<Status> result=Status::Ready;
    const auto fail=[&](Status status){
        Status expected=Status::Ready;result.compare_exchange_strong(expected,status);
        // Let independent transfers finish; a missing language must not
        // cancel a valid soundpack in the same selection.
    };
    const auto worker=[&]{
        JNIEnv* env=nullptr;
#ifndef MUSE_LINUX_UI
        if(vm->AttachCurrentThread(&env,nullptr)!=JNI_OK){fail(Status::NetworkError);return;}
#endif
        while(!m_cancelled) {
            auto index=next.fetch_add(1);
            if(index>=m_items.size())break;
            auto& item=*m_items[index];
            Status status=Status::StorageError;
            try{status=download(env,root,item);}catch(...){item.phase=PackagePhase::Failed;}
            item.result=status;
            if(status!=Status::Ready&&status!=Status::Cancelled)fail(status);
        }
#ifndef MUSE_LINUX_UI
        vm->DetachCurrentThread();
#endif
    };
    std::vector<std::thread> workers;
    try {
        for(size_t i=1,count=std::min(concurrentPacks,m_items.size());i<count;++i)workers.emplace_back(worker);
        if(!m_items.empty())worker();
    }catch(...){fail(Status::NetworkError);}
    for(auto& t:workers)t.join();
    return result!=Status::Ready?result.load():m_cancelled?Status::Cancelled:Status::Ready;
}

static std::vector<uint8_t> readExactLanguageCache(JavaVM* vm,const PackageSpec& spec,const std::filesystem::path& path)
{
    if(path.empty()||!validPackage(spec))return {};
    const packageTransfer::File f(::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
    uint64_t bytes=0;
    if(!packageTransfer::regularSize(f,bytes)||bytes!=spec.bytes)return {};
#ifdef MUSE_LINUX_UI
    if(!hashMatchesLinux(f,spec.sha256))return {};
#else
    JNIEnv* env=nullptr;
    if(!vm||vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK||
       !hashMatches(env,f,spec.sha256))return {};
#endif
    if(::lseek(f.fd,0,SEEK_SET)<0)return {};
    std::vector<uint8_t> data(size_t(bytes),uint8_t{});
    for(size_t offset=0;offset<data.size();) {
        auto n=::read(f.fd,data.data()+offset,data.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return {};
        offset+=size_t(n);
    }
    if(!localization::LanguagePack::decode(data,spec.locale))return {};
    return data;
}
std::vector<uint8_t> PackageDownload::readLegacyLanguage(JavaVM* vm,const std::filesystem::path& root,InterfaceLanguage language)
{
    try {
        const PackageId id{PackageKind::Language,size_t(language)};
        if(!packageSpec(id))return {};
        if(auto legacy=legacyV68LanguagePackageSpec(id))
            return readExactLanguageCache(vm,*legacy,legacyV68LanguagePackagePath(root,id));
        return {};
    }catch(...){return {};}
}
std::vector<uint8_t> PackageDownload::readCurrentLanguage(JavaVM* vm,const std::filesystem::path& root,InterfaceLanguage language)
{
    try {
        const PackageId id{PackageKind::Language,size_t(language)};
        if(auto current=packageSpec(id))
            return readExactLanguageCache(vm,*current,packagePath(root,id));
        return {};
    }catch(...){return {};}
}
std::vector<uint8_t> PackageDownload::readLanguage(JavaVM* vm,const std::filesystem::path& root,InterfaceLanguage language)
{
    try {
        const PackageId id{PackageKind::Language,size_t(language)};
        const auto current=packageSpec(id);
        if(!current)return {};
        if(auto data=readCurrentLanguage(vm,root,language);!data.empty())return data;
        // Existing v68 installed bytes are usable pending the current download.
        // Exact previous digest and successful locale/schema decode required.
        return readLegacyLanguage(vm,root,language);
    }catch(...){return {};}
}

PackageStatus PackageDownload::download(JNIEnv* env,const std::filesystem::path& root,Item& item)
{
    auto spec=packageSpec(item.id);
    if(!spec)return Status::IntegrityError;
#ifdef MUSE_PACKAGE_FIXTURE_TEST
    // Deliberately Linux-test-only: exact catalog bytes from a local fixture.
    // Do not publish a synthetic remote tag or bypass integrity checks.
    const char* fixture=std::getenv("MUSE_PACKAGE_FIXTURE_DIR");
    if(fixture&&item.id.kind==PackageKind::Language)spec->remoteTag="local-test";
#endif
    const auto transport=[&](const std::string& url,const packageTransfer::File& file,uint64_t offset,uint64_t size,
                             const std::atomic<bool>& cancelled,std::atomic<uint64_t>& received,auto notify){
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        if(fixture&&item.id.kind==PackageKind::Language) {
            const auto source=std::filesystem::path(fixture)/std::string(spec->filename);
            const File input(::open(source.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
            uint64_t actual=0;
            if(!packageTransfer::regularSize(input,actual)||actual!=size||::lseek(input.fd,off_t(offset),SEEK_SET)<0)
                return TransferResult::Unavailable;
            std::array<uint8_t,8192> buffer{};
            while(offset<size&&!cancelled) {
                auto n=::read(input.fd,buffer.data(),std::min<uint64_t>(buffer.size(),size-offset));
                if(n<0&&errno==EINTR)continue;
                if(n<=0)return TransferResult::Retry;
                for(ssize_t i=0;i<n;) {
                    auto written=::write(file.fd,buffer.data()+i,size_t(n-i));
                    if(written<0&&errno==EINTR)continue;
                    if(written<=0)return TransferResult::StorageError;
                    i+=written;offset+=uint64_t(written);received+=uint64_t(written);
                }
                notify(true);
                std::this_thread::sleep_for(35ms);
            }
            return cancelled?TransferResult::Cancelled:TransferResult::Complete;
        }
#endif
#ifdef MUSE_LINUX_UI
        return receiveLinux(url,file,offset,size,cancelled,received,notify);
#else
        return receive(env,url,file,offset,size,cancelled,received,notify);
#endif
    };
    const auto digest=[&](const packageTransfer::File& file,std::string_view expected){
#ifdef MUSE_LINUX_UI
        return hashMatchesLinux(file,expected);
#else
        return hashMatches(env,file,expected);
#endif
    };
    return packageTransfer::install(*spec,packagePath(root,item.id),m_cancelled,item.received,item.phase,transport,digest,[&]{notifyFrame();});
}
}
