// SPDX-License-Identifier: GPL-3.0-only
#include "video_export.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <unistd.h>
#if defined(__ANDROID__)
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#include <media/NdkMediaMuxer.h>
#elif defined(__linux__)
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>
#include <poll.h>
#include <thread>
#include <chrono>
extern char** environ;
#endif

namespace muse::android {
namespace {
bool transferAt(int fd, uint8_t* bytes, size_t count, off_t offset, bool write)
{
    while (count) {
        const auto n = write ? ::pwrite(fd, bytes, count, offset) : ::pread(fd, bytes, count, offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        bytes += n; count -= n; offset += n;
    }
    return true;
}
uint8_t yuv(int value) { return uint8_t(std::clamp(value, 16, 240)); }
void rgbToYuv(unsigned r, unsigned g, unsigned b, uint8_t& y, uint8_t& u, uint8_t& v)
{
    // BT.601 limited range, standard I420 and broad hardware compatibility.
    y = yuv(((66*r + 129*g + 25*b + 128) >> 8) + 16);
    u = yuv(((-38*int(r) - 74*int(g) + 112*int(b) + 128) >> 8) + 128);
    v = yuv(((112*int(r) - 94*int(g) - 18*int(b) + 128) >> 8) + 128);
}

#if defined(__ANDROID__)
using Codec = std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)>;
using Format = std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)>;
Codec configuredCodec(const VideoOptions& options, int colorFormat)
{
    Codec codec(AMediaCodec_createEncoderByType("video/avc"), AMediaCodec_delete);
    Format format(AMediaFormat_new(), AMediaFormat_delete);
    if (!codec || !format) return Codec(nullptr, AMediaCodec_delete);
    AMediaFormat_setString(format.get(), AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_WIDTH, options.width);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_HEIGHT, options.height);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_COLOR_FORMAT, colorFormat);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_BIT_RATE, options.bitrate());
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_FRAME_RATE, options.fps);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
    // Baseline means no B frames, hence monotonic presentation timestamps.
    AMediaFormat_setInt32(format.get(), "profile", 1);
    if (AMediaCodec_configure(codec.get(), format.get(), nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) != AMEDIA_OK)
        return Codec(nullptr, AMediaCodec_delete);
    return codec;
}
constexpr int aacRateIndex(int rate) { return rate == 48000 ? 3 : rate == 44100 ? 4 : rate == 32000 ? 5 : -1; }
bool addAacPackets(AMediaMuxer* muxer, ssize_t track, int fd, const VideoOptions& o, size_t frames, const std::atomic_bool& cancelled)
{
    const int64_t leadingUs = int64_t(o.leadingSec * 1000000.);
    const int64_t endUs = int64_t(frames) * 1000000 / o.fps;
    std::array<uint8_t, 8192> packet{};
    size_t packetIndex = 0;
    off_t offset = 0;
    while (!cancelled) {
        const int64_t pts = leadingUs + int64_t(packetIndex) * 1024 * 1000000 / o.audioRate;
        if (pts >= endUs) break;
        auto count = ::pread(fd, packet.data(), 7, offset);
        if (count < 0 && errno == EINTR) continue;
        if (!count) break;
        if (count != 7 || packet[0] != 0xff || (packet[1] & 0xf6) != 0xf0
            || (packet[2] >> 6) != 1 || ((packet[2] >> 2) & 15) != aacRateIndex(o.audioRate)
            || ((packet[2] & 1) << 2 | (packet[3] >> 6)) != 2 || (packet[6] & 3) != 0) return false;
        const size_t header = (packet[1] & 1) ? 7 : 9;
        const size_t length = ((packet[3] & 3) << 11) | (packet[4] << 3) | (packet[5] >> 5);
        if (length <= header || length > packet.size()
            || !transferAt(fd, packet.data(), length - header, offset + header, false)) return false;
        AMediaCodecBufferInfo info{};
        info.size = int32_t(length - header);
        info.presentationTimeUs = pts;
        if (AMediaMuxer_writeSampleData(muxer, size_t(track), packet.data(), &info) != AMEDIA_OK) return false;
        offset += length; ++packetIndex;
    }
    return !cancelled && packetIndex > 0;
}
#elif defined(__linux__)
const char* ffmpegPath()
{
    for (auto path : {"/usr/bin/ffmpeg", "/usr/local/bin/ffmpeg"}) if (::access(path, X_OK) == 0) return path;
    return nullptr;
}
#endif
}

bool VideoOptions::valid() const
{
    return !(reflow && followPageWidth) && (height == 360 || height == 480 || height == 720 || height == 1080 || height == 1440 || height == 2160)
        && width == (height == 480 ? 854 : height * 16 / 9)
        && (fps == 24 || fps == 25 || fps == 30 || fps == 60)
        && (audioRate == 32000 || audioRate == 44100 || audioRate == 48000)
        && audioKbps >= 32 && audioKbps <= 320
        && std::isfinite(leadingSec) && leadingSec >= 0. && leadingSec <= 30.
        && std::isfinite(trailingSec) && trailingSec >= 0. && trailingSec <= 30.;
}
int VideoOptions::bitrate() const
{
    // Original VideoWriter::makeConfig bitrate table.
    const bool high = fps >= 35;
    return int(1000000 * (height == 2160 ? (high ? 60 : 40) : height == 1440 ? (high ? 24 : 16)
                      : height == 1080 ? (high ? 15 : 10) : height == 720 ? (high ? 7.5 : 5)
                      : height == 480 ? (high ? 4 : 2.5) : (high ? 1.5 : 1)));
}

bool VideoFrames::append(const RasterPage& image, const SizeF& scoreSize)
{
    if (m_pendingRows || !m_options.valid() || m_fd < 0 || !std::isfinite(scoreSize.width()) || !std::isfinite(scoreSize.height()) || scoreSize.width() <= 0 || scoreSize.height() <= 0
        || image.size.width() <= 0 || image.size.height() <= 0
        || image.rgba.size() != size_t(image.size.width())*image.size.height()*4) return false;
    const int w=m_options.width, h=m_options.height, sw=image.size.width(), sh=image.size.height();
    const double scale = std::min(double(w)/scoreSize.width(), double(h)/scoreSize.height());
    const int dw = std::max(2, std::min(w, int(scoreSize.width()*scale) & ~1));
    const int dh = std::max(2, std::min(h, int(scoreSize.height()*scale) & ~1));
    const int x0 = ((w-dw)/2)&~1, y0 = ((h-dh)/2)&~1;
    const size_t area = size_t(w)*h;
    std::vector<uint8_t> result(m_options.frameBytes(), 128);
    std::fill(result.begin(), result.begin()+area, 16); // original video black margins
    for (int y=0;y<dh;y+=2) for (int x=0;x<dw;x+=2) {
        unsigned uSum=0, vSum=0;
        for (int dy=0;dy<2;++dy) for (int dx=0;dx<2;++dx) {
            const size_t pos = (size_t(std::min(sh-1,(y+dy)*sh/dh))*sw+std::min(sw-1,(x+dx)*sw/dw))*4;
            const auto* rgba = image.rgba.data()+pos;
            uint8_t Y,U,V;
            rgbToYuv(rgba[0],rgba[1],rgba[2],Y,U,V);
            result[size_t(y0+y+dy)*w+x0+x+dx]=Y;
            uSum+=U;vSum+=V;
        }
        const size_t uv=size_t((y0+y)/2)*(w/2)+(x0+x)/2;
        result[area+uv]=uint8_t(uSum/4);result[area+area/4+uv]=uint8_t(vSum/4);
    }
    const auto offset = m_nextOffset;
    // Bound disk use to 2 GB of page images, independent of recording time.
    if (offset+result.size()>uint64_t(2)*1024*1024*1024
        || !transferAt(m_fd,result.data(),result.size(),off_t(offset),true)) return false;
    m_pages.push_back({scoreSize, RectF(x0,y0,dw,dh),offset,h,false});
    m_nextOffset+=result.size();
    return true;
}
std::optional<VideoPagePlacement> VideoFrames::beginWidthPage(const SizeF& scoreSize)
{
    if(m_pendingRows||!m_options.valid()||m_fd<0||!std::isfinite(scoreSize.width())||!std::isfinite(scoreSize.height())
       ||scoreSize.width()<=0||scoreSize.height()<=0)return {};
    const int w=m_options.width,h=m_options.height;
    const double scaled=double(w)*scoreSize.height()/scoreSize.width();
    // Reject pathological paper dimensions before narrowing, multiplying or allocating.
    if(!std::isfinite(scaled)||scaled<1.||scaled>double(std::numeric_limits<int>::max()-2))return {};
    const auto contentH=std::max(2,int(std::ceil(scaled/2.))*2);
    const int height=std::max(h,contentH);
    const uint64_t bytes=uint64_t(w)*height*3/2;
    constexpr uint64_t limit=uint64_t(2)*1024*1024*1024;
    if(bytes>limit-m_nextOffset)return {};
    VideoPagePlacement p{scoreSize,RectF(0.,(height-contentH)/2.,w,contentH),m_nextOffset,height,true};
    // Sparse reservation: the following strips fill every byte, and nothing reads
    // this page until preparation has finished. No tall-page allocation.
    if(::ftruncate(m_fd,off_t(m_nextOffset+bytes))!=0)return {};
    m_pages.push_back(p);m_nextOffset+=bytes;m_pendingRows=height;
    return p;
}

bool VideoFrames::writeWidthStrip(const RasterPage& strip,int firstRow)
{
    if(!m_pendingRows||m_pages.empty())return false;
    const auto& p=m_pages.back();
    const int w=m_options.width,n=strip.size.height();
    if(firstRow!=p.rasterHeight-m_pendingRows||firstRow%2||n<=0||n%2||n>m_pendingRows||strip.size.width()!=w
        ||strip.rgba.size()!=size_t(w)*n*4)return false;
    const size_t area=size_t(w)*n,whole=size_t(w)*p.rasterHeight;
    // At 4K a 512-row strip uses about 3 MB of I420, regardless of paper length.
    std::vector<uint8_t> yuvStrip(area*3/2);
    for(int y=0;y<n;y+=2)for(int x=0;x<w;x+=2){
        unsigned us=0,vs=0;
        for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){
            const auto i=size_t(y+dy)*w+x+dx;
            const auto* rgb=strip.rgba.data()+i*4;
            uint8_t Y,U,V;rgbToYuv(rgb[0],rgb[1],rgb[2],Y,U,V);
            yuvStrip[i]=Y;us+=U;vs+=V;
        }
        const auto i=size_t(y/2)*(w/2)+x/2;
        yuvStrip[area+i]=uint8_t(us/4);yuvStrip[area+area/4+i]=uint8_t(vs/4);
    }
    const auto base=p.diskOffset;
    if(!transferAt(m_fd,yuvStrip.data(),area,off_t(base+size_t(firstRow)*w),true)
       ||!transferAt(m_fd,yuvStrip.data()+area,area/4,off_t(base+whole+size_t(firstRow/2)*(w/2)),true)
       ||!transferAt(m_fd,yuvStrip.data()+area+area/4,area/4,off_t(base+whole+whole/4+size_t(firstRow/2)*(w/2)),true))return false;
    m_pendingRows-=n;
    return true;
}

bool VideoFrames::readViewport(size_t page,int top,std::span<uint8_t> dst) const
{
    if(m_pendingRows||page>=m_pages.size()||dst.size()!=m_options.frameBytes())return false;
    const auto& p=m_pages[page];
    const int w=m_options.width,h=m_options.height;
    if(top<0||top%2||top>p.rasterHeight-h)return false;
    const size_t area=size_t(w)*h,whole=size_t(w)*p.rasterHeight;
    const auto base=p.diskOffset;
    return transferAt(m_fd,dst.data(),area,off_t(base+size_t(top)*w),false)
        &&transferAt(m_fd,dst.data()+area,area/4,off_t(base+whole+size_t(top/2)*(w/2)),false)
        &&transferAt(m_fd,dst.data()+area+area/4,area/4,off_t(base+whole+whole/4+size_t(top/2)*(w/2)),false);
}
bool VideoFrames::read(size_t page,std::span<uint8_t> dst) const
{
    return readViewport(page,0,dst);
}

bool VideoFrames::planCamera(std::span<VideoPosition> positions) const
{
    if(m_pendingRows||!m_options.valid())return false;
    const double h=m_options.height;
    for(size_t begin=0;begin<positions.size();){
        const size_t page=positions[begin].page;
        if(page>=m_pages.size())return false;
        size_t end=begin+1;while(end<positions.size()&&positions[end].page==page)++end;
        const auto& p=m_pages[page];
        const double maxTop=std::max(0.,p.rasterHeight-h);
        if(!p.widthCamera||maxTop<=0.){
            for(size_t i=begin;i<end;++i)positions[i].cameraTop=0.;
            begin=end;continue;
        }
        const double sy=p.pixels.height()/p.scoreSize.height();
        auto cursorBounds=[&](size_t i)->std::optional<std::pair<double,double>>{
            const auto& v=positions[i];
            if(!v.visible||!v.cursor.isValid()||!std::isfinite(v.cursor.top())||!std::isfinite(v.cursor.bottom()))return {};
            const double top=p.pixels.top()+v.cursor.top()*sy,bottom=p.pixels.top()+v.cursor.bottom()*sy;
            if(!std::isfinite(top)||!std::isfinite(bottom))return {};
            return std::pair{top,bottom};
        };
        auto wanted=[&](const std::pair<double,double>& b){
            return std::clamp((b.first+b.second-h)/2.,0.,maxTop);
        };
        // A stationary viewport while the cursor is visible. When the playing
        // system leaves it, cut directly to a centered framing in one frame.
        // This is independent of frame rate and never scrolls between systems.
        double top=0.;
        for(size_t i=begin;i<end;++i){
            if(const auto b=cursorBounds(i)){
                const bool tall=b->second-b->first>h;
                const double center=(b->first+b->second)/2.;
                const bool outside=tall?(center<top||center>top+h)
                    :(b->first<top||b->second>top+h);
                if(outside)top=wanted(*b);
            }
            positions[i].cameraTop=std::clamp(top,0.,maxTop);
        }
        // The next page is a real cut, never a glide through unrelated paper.
        begin=end;
    }
    return true;
}

bool VideoFrames::frame(const VideoPosition& position,std::span<uint8_t> dst)
{
    if (position.page>=m_pages.size() || dst.size()!=m_options.frameBytes()) return false;
    const auto& placement=m_pages[position.page];
    const double requested=std::isfinite(position.cameraTop)?position.cameraTop:0.;
    const int cropTop=placement.widthCamera
        ? (int(std::clamp(requested,0.,double(placement.rasterHeight-m_options.height)))&~1):0;
    if (m_cachedPage!=position.page||m_cachedTop!=cropTop) {
        m_cached.resize(dst.size());
        if (!readViewport(position.page,cropTop,m_cached)) return false;
        m_cachedPage=position.page;m_cachedTop=cropTop;
    }
    std::copy(m_cached.begin(),m_cached.end(),dst.begin());
    if (!position.visible || !position.cursor.isValid() || !std::isfinite(position.cursor.left())
        || !std::isfinite(position.cursor.top()) || !std::isfinite(position.cursor.right()) || !std::isfinite(position.cursor.bottom())) return true;
    const auto& p=m_pages[position.page];
    const auto sx=p.pixels.width()/p.scoreSize.width(), sy=p.pixels.height()/p.scoreSize.height();
    const int w=m_options.width,h=m_options.height;
    const double cursorLeft=p.pixels.left()+position.cursor.left()*sx;
    const double cursorRight=p.pixels.left()+position.cursor.right()*sx;
    if(!std::isfinite(cursorLeft)||!std::isfinite(cursorRight)||cursorRight<=0.||cursorLeft>=w)return true;
    const int left=int(std::clamp(cursorLeft,0.,double(w)));
    const int right=int(std::clamp(cursorRight+.5,double(std::min(w,left+2)),double(w)));
    const double cursorTop=p.pixels.top()+position.cursor.top()*sy-cropTop;
    const double cursorBottom=p.pixels.top()+position.cursor.bottom()*sy-cropTop;
    if(!std::isfinite(cursorTop)||!std::isfinite(cursorBottom)||cursorBottom<=0.||cursorTop>=h)return true;
    const int top=int(std::clamp(cursorTop,0.,double(h)));
    const int bottom=int(std::clamp(cursorBottom+.5,double(top),double(h)));
    uint8_t Y,U,V; rgbToYuv(2,109,203,Y,U,V); // original cursor color, 127 alpha
    const size_t area=size_t(w)*h;
    for(int y=top;y<bottom;++y) for(int x=left;x<right;++x) {auto& sample=dst[size_t(y)*w+x];sample=uint8_t((unsigned(sample)+Y)/2);}
    for(int y=top/2;y<(bottom+1)/2;++y) for(int x=left/2;x<(right+1)/2;++x) {
        const size_t uv=size_t(y)*(w/2)+x; dst[area+uv]=uint8_t((unsigned(dst[area+uv])+U)/2);dst[area+area/4+uv]=uint8_t((unsigned(dst[area+area/4+uv])+V)/2);
    }
    return true;
}

bool videoExportAvailable()
{
#if defined(__ANDROID__)
    Codec codec(AMediaCodec_createEncoderByType("video/avc"), AMediaCodec_delete);
    return bool(codec);
#elif defined(__linux__)
    return ffmpegPath()!=nullptr;
#else
    return false;
#endif
}
bool videoResolutionAvailable(const VideoOptions& options)
{
    if (!options.valid()) return false;
#if defined(__ANDROID__)
    return bool(configuredCodec(options,19)) || bool(configuredCodec(options,21));
#else
    return videoExportAvailable();
#endif
}

bool encodeScoreVideo(int outputFd,int audioFd,VideoFrames& pages,std::span<const VideoPosition> positions,
                      const std::atomic_bool& cancelled,const std::function<void(unsigned)>& progress)
{
    const auto& o=pages.options();
    if (outputFd<0 || !o.valid() || positions.empty() || !pages.pageCount() || cancelled
        || positions.size()>size_t(o.fps)*60*60*4) return false;
    std::vector<uint8_t> frame(o.frameBytes());
#if defined(__ANDROID__)
    auto codec=configuredCodec(o,19);
    bool semiPlanar=false;
    if(!codec){codec=configuredCodec(o,21);semiPlanar=true;}
    if(!codec || AMediaCodec_start(codec.get())!=AMEDIA_OK)return false;
    std::unique_ptr<AMediaMuxer,decltype(&AMediaMuxer_delete)> muxer(AMediaMuxer_new(outputFd,AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4), AMediaMuxer_delete);
    if(!muxer)return false;
    ssize_t videoTrack=-1,audioTrack=-1;
    if(audioFd>=0){
        Format audio(AMediaFormat_new(), AMediaFormat_delete);
        if(!audio)return false;
        AMediaFormat_setString(audio.get(),AMEDIAFORMAT_KEY_MIME,"audio/mp4a-latm");
        AMediaFormat_setInt32(audio.get(),AMEDIAFORMAT_KEY_SAMPLE_RATE,o.audioRate);
        AMediaFormat_setInt32(audio.get(),AMEDIAFORMAT_KEY_CHANNEL_COUNT,2);
        AMediaFormat_setInt32(audio.get(),AMEDIAFORMAT_KEY_BIT_RATE,o.audioKbps*1000);
        const uint16_t asc=uint16_t((2<<11)|(aacRateIndex(o.audioRate)<<7)|(2<<3));
        uint8_t config[]{uint8_t(asc>>8),uint8_t(asc)};
        AMediaFormat_setBuffer(audio.get(),"csd-0",config,sizeof(config));
        audioTrack=AMediaMuxer_addTrack(muxer.get(),audio.get());
        if(audioTrack<0)return false;
    }
    int32_t stride=o.width,sliceHeight=o.height;
    {
        Format input(AMediaCodec_getInputFormat(codec.get()), AMediaFormat_delete);
        int32_t value=0;
        if(input&&AMediaFormat_getInt32(input.get(),"stride",&value)&&value>=o.width)stride=value;
        if(input&&AMediaFormat_getInt32(input.get(),"slice-height",&value)&&value>=o.height)sliceHeight=value;
    }
    if(stride%2||sliceHeight%2||stride>8192||sliceHeight>8192)return false;
    const size_t paddedArea=size_t(stride)*sliceHeight, paddedBytes=paddedArea*3/2;
    bool started=false,ended=false;
    size_t packets=0;
    auto drain=[&](int timeout){
        AMediaCodecBufferInfo info{};
        const auto index=AMediaCodec_dequeueOutputBuffer(codec.get(),&info,timeout);
        if(index==AMEDIACODEC_INFO_TRY_AGAIN_LATER||index==AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)return true;
        if(index==AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED){
            if(started)return false;
            Format format(AMediaCodec_getOutputFormat(codec.get()), AMediaFormat_delete);
            if(!format)return false;
            videoTrack=AMediaMuxer_addTrack(muxer.get(),format.get());
            started=videoTrack>=0&&AMediaMuxer_start(muxer.get())==AMEDIA_OK;
            return started;
        }
        if(index<0)return false;
        size_t cap=0;
        const uint8_t* bytes=AMediaCodec_getOutputBuffer(codec.get(),index,&cap);
        bool ok=true;
        if(info.size>0&&!(info.flags&AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)){
            ok=started&&bytes&&info.offset>=0&&size_t(info.offset)<=cap&&size_t(info.size)<=cap-size_t(info.offset);
            if(ok)ok=AMediaMuxer_writeSampleData(muxer.get(),size_t(videoTrack),bytes,&info)==AMEDIA_OK;
            if(ok)++packets;
        }
        ended=(info.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)!=0;
        return AMediaCodec_releaseOutputBuffer(codec.get(),index,false)==AMEDIA_OK&&ok;
    };
    auto queue=[&](size_t i,bool eos){
        ssize_t index=-1;
        for(int attempts=0;attempts<500&&!cancelled;++attempts){
            index=AMediaCodec_dequeueInputBuffer(codec.get(),10000);
            if(index>=0)break;
            if(index!=AMEDIACODEC_INFO_TRY_AGAIN_LATER||!drain(0))return false;
        }
        if(index<0)return false;
        size_t cap=0;
        auto* bytes=AMediaCodec_getInputBuffer(codec.get(),index,&cap);
        if(!eos){
            if(!bytes||cap<paddedBytes)return false;
            const size_t area=size_t(o.width)*o.height;
            std::fill(bytes,bytes+paddedArea,16);
            std::fill(bytes+paddedArea,bytes+paddedBytes,128);
            for(int y=0;y<o.height;++y)std::memcpy(bytes+size_t(y)*stride,frame.data()+size_t(y)*o.width,o.width);
            for(int y=0;y<o.height/2;++y) {
                if(semiPlanar) {
                    for(int x=0;x<o.width/2;++x) {
                        size_t n=size_t(y)*(o.width/2)+x, d=paddedArea+size_t(y)*stride+2*x;
                        bytes[d]=frame[area+n];bytes[d+1]=frame[area+area/4+n];
                    }
                } else {
                    size_t n=size_t(y)*o.width/2,d=size_t(y)*stride/2;
                    std::memcpy(bytes+paddedArea+d,frame.data()+area+n,o.width/2);
                    std::memcpy(bytes+paddedArea+paddedArea/4+d,frame.data()+area+area/4+n,o.width/2);
                }
            }
        }
        return AMediaCodec_queueInputBuffer(codec.get(),index,0,eos?0:paddedBytes,int64_t(i)*1000000/o.fps,
                   eos?AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM:0)==AMEDIA_OK&&drain(0);
    };
    bool ok=true;
    for(size_t i=0;i<positions.size()&&!cancelled&&ok;++i){
        ok=pages.frame(positions[i],frame)&&queue(i,false);
        progress(unsigned(99*i/positions.size()));
    }
    if(ok&&!cancelled)ok=queue(positions.size(),true);
    for(int attempt=0;ok&&!ended&&!cancelled&&attempt<1000;++attempt)ok=drain(10000);
    ok=ok&&ended&&packets>0&&started&&!cancelled;
    if(ok&&audioFd>=0)ok=addAacPackets(muxer.get(),audioTrack,audioFd,o,positions.size(),cancelled);
    if(started)ok=AMediaMuxer_stop(muxer.get())==AMEDIA_OK&&ok;
    AMediaCodec_stop(codec.get());
    if(ok)progress(100);
    return ok;
#elif defined(__linux__)
    const char* ffmpeg=ffmpegPath();
    if(!ffmpeg)return false;
    int pipeFds[2];
    if(pipe2(pipeFds,O_CLOEXEC)!=0)return false;
    // Dedicated inherited descriptors avoid collisions with stdin or source fd.
    int out=fcntl(outputFd,F_DUPFD_CLOEXEC,20), sound=audioFd<0?-1:fcntl(audioFd,F_DUPFD_CLOEXEC,20);
    if(out<0||(audioFd>=0&&sound<0)){close(pipeFds[0]);close(pipeFds[1]);if(out>=0)close(out);return false;}
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions,pipeFds[0],0);
    posix_spawn_file_actions_adddup2(&actions,out,4);
    if(sound>=0)posix_spawn_file_actions_adddup2(&actions,sound,5);
    if(pipeFds[1]!=4 && pipeFds[1]!=5 && pipeFds[1]!=0) posix_spawn_file_actions_addclose(&actions,pipeFds[1]);
    // Do not close duplicated target fd when pipe happens to use descriptor 4/5.
    std::vector<std::string> args={ffmpeg,"-nostdin","-hide_banner","-loglevel","error","-y","-f","rawvideo","-pix_fmt","yuv420p","-video_size",
        std::to_string(o.width)+"x"+std::to_string(o.height),"-framerate",std::to_string(o.fps),"-i","pipe:0"};
    if(sound>=0)args.insert(args.end(),{"-itsoffset",std::to_string(o.leadingSec),"-f","aac","-i","/proc/self/fd/5","-map","0:v:0","-map","1:a:0","-c:a","copy"});
    else args.insert(args.end(),{"-map","0:v:0","-an"});
    args.insert(args.end(),{"-c:v","libx264","-preset","veryfast","-threads","2","-pix_fmt","yuv420p","-b:v",std::to_string(o.bitrate()),
        "-g",std::to_string(o.fps),"-t",std::to_string(double(positions.size())/o.fps),"-movflags","+faststart","-f","mp4","/proc/self/fd/4"});
    std::vector<char*> argv;for(auto& a:args)argv.push_back(a.data());argv.push_back(nullptr);
    pid_t pid=-1;const int error=posix_spawn(&pid,ffmpeg,&actions,nullptr,argv.data(),environ);
    posix_spawn_file_actions_destroy(&actions);close(out);if(sound>=0)close(sound);close(pipeFds[0]);
    if(error){close(pipeFds[1]);return false;}
    fcntl(pipeFds[1],F_SETFL,O_NONBLOCK);
    // Block SIGPIPE only in this worker; otherwise early FFmpeg failure kills the app.
    sigset_t mask,old;sigemptyset(&mask);sigaddset(&mask,SIGPIPE);pthread_sigmask(SIG_BLOCK,&mask,&old);
    bool ok=true;
    for(size_t i=0;i<positions.size()&&ok&&!cancelled;++i){
        ok=pages.frame(positions[i],frame);
        size_t offset=0;
        while(ok&&offset<frame.size()&&!cancelled){
            const auto n=::write(pipeFds[1],frame.data()+offset,frame.size()-offset);
            if(n>0){offset+=size_t(n);continue;}
            if(n<0&&(errno==EAGAIN||errno==EINTR)){pollfd p{pipeFds[1],POLLOUT,0};poll(&p,1,100);continue;}
            ok=false;
        }
        progress(unsigned(99*i/positions.size()));
    }
    close(pipeFds[1]);
    if(!sigismember(&old,SIGPIPE)){timespec wait{};while(sigtimedwait(&mask,nullptr,&wait)>=0){}}
    pthread_sigmask(SIG_SETMASK,&old,nullptr);
    int status=0;
    for(;;){
        if(!ok||cancelled)kill(pid,SIGKILL);
        const auto done=waitpid(pid,&status,WNOHANG);
        if(done==pid)break;
        if(done<0&&errno!=EINTR){ok=false;break;}
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    ok=ok&&!cancelled&&WIFEXITED(status)&&WEXITSTATUS(status)==0;
    if(ok)progress(100);
    return ok;
#else
    return false;
#endif
}
}
