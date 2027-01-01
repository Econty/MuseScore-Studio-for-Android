// SPDX-License-Identifier: GPL-3.0-only
#include "page_export.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <locale>
#include <sstream>

#include <unistd.h>
#include <sys/stat.h>
#include <zlib.h>

#include "draw/types/fontstypes.h"

namespace muse::android {
namespace {
void appendUint32(ByteArray& bytes, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<uint8_t>(value >> shift));
    }
}

void pngChunk(ByteArray& bytes, const char* name, const ByteArray& payload)
{
    appendUint32(bytes, static_cast<uint32_t>(payload.size()));
    const auto id = reinterpret_cast<const uint8_t*>(name);
    bytes.push_back(id, 4);
    uLong checksum = crc32(crc32(0L, Z_NULL, 0), id, 4);
    if (!payload.empty()) {
        bytes.push_back(payload);
        checksum = crc32(checksum, payload.constData(), payload.size());
    }
    appendUint32(bytes, static_cast<uint32_t>(checksum));
}

ByteArray deflateBytes(const uint8_t* bytes, size_t length)
{
    uLongf capacity = compressBound(length);
    ByteArray result(capacity);
    if (compress2(result.data(), &capacity, bytes, length, Z_DEFAULT_COMPRESSION) != Z_OK) {
        return {};
    }
    result.resize(capacity);
    return result;
}

bool validRaster(const RasterPage& image)
{
    return image.size.width() > 0 && image.size.height() > 0
           && image.rgba.size() == static_cast<size_t>(image.size.width()) * image.size.height() * 4;
}

std::ostringstream pdfText()
{
    std::ostringstream result;
    result.imbue(std::locale::classic());
    result << std::fixed << std::setprecision(6);
    return result;
}
}

ByteArray encodePng(const RasterPage& image, unsigned dpi)
{
    return encodePngAtResolution(image, static_cast<unsigned>(std::lround(dpi / 0.0254)));
}

ByteArray encodePngAtResolution(const RasterPage& image, unsigned dotsPerMeter)
{
    if (!validRaster(image)) {
        return {};
    }
    const size_t stride = static_cast<size_t>(image.size.width()) * 4;
    struct Deflater {
        z_stream stream {};
        bool initialized = deflateInit(&stream, Z_DEFAULT_COMPRESSION) == Z_OK;
        ~Deflater() { if (initialized) { deflateEnd(&stream); } }
    } deflater;
    if (!deflater.initialized) {
        return {};
    }
    auto& stream = deflater.stream;
    ByteArray compressed;
    std::array<uint8_t, 64 * 1024> output;
    const auto compressRow = [&](int flush) {
        int result;
        do {
            stream.avail_out = output.size();
            stream.next_out = output.data();
            result = deflate(&stream, flush);
            compressed.push_back(output.data(), output.size() - stream.avail_out);
        } while (result == Z_OK && (stream.avail_in > 0 || flush == Z_FINISH));
        return result == (flush == Z_FINISH ? Z_STREAM_END : Z_OK);
    };
    std::vector<uint8_t> row(stride + 1);
    row[0] = 1; // PNG Sub filter
    for (int y = 0; y < image.size.height(); ++y) {
        const uint8_t* source = image.rgba.data() + stride * y;
        std::copy_n(source, 4, row.data() + 1);
        for (size_t x = 4; x < stride; ++x) {
            row[x + 1] = static_cast<uint8_t>(source[x] - source[x - 4]);
        }
        stream.next_in = row.data();
        stream.avail_in = row.size();
        if (!compressRow(Z_NO_FLUSH)) {
            return {};
        }
    }
    if (!compressRow(Z_FINISH) || compressed.empty()) {
        return {};
    }
    ByteArray png("\x89PNG\r\n\x1a\n", 8);
    ByteArray header;
    appendUint32(header, image.size.width());
    appendUint32(header, image.size.height());
    constexpr uint8_t rgba[] { 8, 6, 0, 0, 0 };
    header.push_back(rgba, sizeof(rgba));
    pngChunk(png, "IHDR", header);
    if (dotsPerMeter) {
        ByteArray resolution;
        appendUint32(resolution, dotsPerMeter);
        appendUint32(resolution, dotsPerMeter);
        resolution.push_back(1);
        pngChunk(png, "pHYs", resolution);
    }
    pngChunk(png, "IDAT", compressed);
    pngChunk(png, "IEND", {});
    return png;
}

PdfWriter::PdfWriter(int fd)
    : m_fd(fd)
{
    append("%PDF-1.4\n%\xe2\xe3\xcf\xd3\n");
}

bool PdfWriter::append(std::string_view bytes)
{
    if (!m_valid) {
        return false;
    }
    while (!bytes.empty()) {
        const auto written = ::write(m_fd, bytes.data(), bytes.size());
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            m_valid = false;
            return false;
        }
        m_written += written;
        bytes.remove_prefix(static_cast<size_t>(written));
    }
    return true;
}

bool PdfWriter::object(size_t number, std::string_view body)
{
    m_offsets[number] = m_written;
    return append(std::to_string(number) + " 0 obj\n") && append(body) && append("\nendobj\n");
}

size_t PdfWriter::stream(std::string_view data, std::string_view options)
{
    const auto compressed = deflateBytes(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    if (compressed.empty()) {
        return 0;
    }
    const size_t id = m_offsets.size();
    m_offsets.push_back(m_written);
    const auto prefix = std::to_string(id) + " 0 obj\n<< /Length " + std::to_string(compressed.size()) + " /Filter /FlateDecode "
                        + std::string(options) + " >>\nstream\n";
    return append(prefix) && append({ compressed.constChar(), compressed.size() }) && append("\nendstream\nendobj\n") ? id : 0;
}

bool PdfWriter::addPage(const SizeF& paper, const PdfPage& page, const RasterPage* raster)
{
    if (!(paper.width() > 0. && paper.height() > 0.) || (page.needsRaster && (!raster || !validRaster(*raster)))) {
        return false;
    }
    const double width = 72. * paper.width() / draw::DPI;
    const double height = 72. * paper.height() / draw::DPI;
    auto commands = pdfText();
    auto resources = pdfText();
    if (page.needsRaster) {
        std::string rgb, alpha;
        rgb.reserve(raster->rgba.size() / 4 * 3);
        alpha.reserve(raster->rgba.size() / 4);
        bool hasAlpha = false;
        for (size_t pixel = 0; pixel < raster->rgba.size(); pixel += 4) {
            rgb.append(reinterpret_cast<const char*>(raster->rgba.data() + pixel), 3);
            alpha.push_back(static_cast<char>(raster->rgba[pixel + 3]));
            hasAlpha = hasAlpha || raster->rgba[pixel + 3] != 255;
        }
        const auto dimensions = " /BitsPerComponent 8 /Width " + std::to_string(raster->size.width())
                                + " /Height " + std::to_string(raster->size.height());
        auto descriptor = "/Type /XObject /Subtype /Image /ColorSpace /DeviceRGB" + dimensions;
        if (hasAlpha) {
            const size_t mask = stream(alpha, "/Type /XObject /Subtype /Image /ColorSpace /DeviceGray" + dimensions);
            if (!mask) return false;
            descriptor += " /SMask " + std::to_string(mask) + " 0 R";
        }
        const size_t image = stream(rgb, descriptor);
        if (!image) {
            return false;
        }
        commands << "q " << width << " 0 0 " << height << " 0 0 cm /Artwork Do Q\n";
        resources << "/XObject << /Artwork " << image << " 0 R >> ";
    } else {
        commands << "q " << 72. / draw::DPI << " 0 0 " << -72. / draw::DPI << " 0 " << height << " cm\n"
                 << page.commands << "Q\n";
        if (!page.opacities.empty()) {
            resources << "/ExtGState << ";
            for (const unsigned alpha : page.opacities) {
                resources << "/A" << alpha << " << /CA " << (alpha >> 8) / 255. << " /ca " << (alpha & 255) / 255. << " >> ";
            }
            resources << ">> ";
        }
    }
    const size_t content = stream(commands.str(), {});
    if (!content) {
        return false;
    }
    const size_t id = m_offsets.size();
    m_offsets.push_back(0);
    auto body = pdfText();
    body << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << width << ' ' << height << "] /Resources << "
         << resources.str() << ">> /Contents " << content << " 0 R >>";
    if (!object(id, body.str())) {
        return false;
    }
    m_pages.push_back(id);
    return true;
}

bool PdfWriter::finish()
{
    if(m_finished||m_pages.empty()||!object(1,"<< /Type /Catalog /Pages 2 0 R >>"))return false;
    std::string pages="<< /Type /Pages /Count "+std::to_string(m_pages.size())+" /Kids [";
    for(size_t page:m_pages)pages+=std::to_string(page)+" 0 R ";
    if(!object(2,pages+"] >>")||m_written>9999999999ULL)return false;
    const size_t xref=m_written;
    if(!append("xref\n0 "+std::to_string(m_offsets.size())+"\n"))return false;
    // Ordinary exports have contiguous object IDs; a print subset retains
    // selected page IDs and its own proper cross-reference free chain.
    std::vector<size_t> nextFree(m_offsets.size());size_t firstFree=0;
    for(size_t i=m_offsets.size();i-->1;)if(!m_offsets[i]){nextFree[i]=firstFree;firstFree=i;}
    char first[22];std::snprintf(first,sizeof(first),"%010zu 65535 f \n",firstFree);if(!append(first))return false;
    for(size_t i=1;i<m_offsets.size();++i){
        char line[22];std::snprintf(line,sizeof(line),m_offsets[i]?"%010zu 00000 n \n":"%010zu 00000 f \n",m_offsets[i]?m_offsets[i]:nextFree[i]);
        if(!append(line))return false;
    }
    m_finished=append("trailer\n<< /Size "+std::to_string(m_offsets.size())+" /Root 1 0 R >>\nstartxref\n"+std::to_string(xref)+"\n%%EOF\n");
    return m_finished;
}

bool PdfWriter::writeSelectedPages(int destination,std::span<const size_t> pages) const
{
    if(!m_finished||!m_valid||destination<0||destination==m_fd||pages.empty())return false;
    // Each page has contiguous private resources. Copy just those objects,
    // never unreachable pages that the user did not choose to print.
    for(size_t i=0;i<pages.size();i++)if(pages[i]>=m_pages.size()||(i&&pages[i]<=pages[i-1]))return false;
    struct stat sourceStat{},destStat{};
    if(::fstat(m_fd,&sourceStat)!=0||::fstat(destination,&destStat)!=0)return false;
    if(sourceStat.st_dev==destStat.st_dev&&sourceStat.st_ino==destStat.st_ino)return false;
    if(S_ISREG(destStat.st_mode)&&(::ftruncate(destination,0)!=0||::lseek(destination,0,SEEK_SET)<0))return false;
    PdfWriter output(destination);output.m_offsets.resize(m_pages[pages.back()]+1,0);
    std::array<char,65536> buffer{};
    for(size_t page:pages){
        const size_t firstObject=page?m_pages[page-1]+1:3,lastObject=m_pages[page];
        for(size_t objectId=firstObject;objectId<=lastObject;objectId++){
            const size_t source=m_offsets[objectId];
            const size_t end=objectId+1<m_offsets.size()?m_offsets[objectId+1]:m_offsets[1];
            if(!source||end<=source)return false;
            output.m_offsets[objectId]=output.m_written;
            for(size_t offset=source;offset<end;){
                const auto count=::pread(m_fd,buffer.data(),std::min(buffer.size(),end-offset),off_t(offset));
                if(count<0&&errno==EINTR)continue;
                if(count<=0||!output.append({buffer.data(),size_t(count)}))return false;
                offset+=size_t(count);
            }
        }
        output.m_pages.push_back(lastObject);
    }
    return output.finish();
}
}
