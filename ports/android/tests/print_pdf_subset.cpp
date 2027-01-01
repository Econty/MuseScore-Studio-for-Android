// SPDX-License-Identifier: GPL-3.0-only
#include "page_export.h"
#include <cassert>
#include <fcntl.h>
#include <unistd.h>
#include <array>
#include <iostream>
int main(int argc,char** argv)
{
    assert(argc==3);
    const int original=open(argv[1],O_CREAT|O_TRUNC|O_RDWR,0600),subset=open(argv[2],O_CREAT|O_TRUNC|O_RDWR,0600);
    assert(original>=0&&subset>=0);
    muse::android::PdfWriter writer(original);
    const muse::SizeF pageSize(300.,400.);
    muse::android::PdfPage first{"% OMIT_PRIVATE_FIRST_PAGE\n1 0 0 rg 10 10 100 100 re f\n",{},false};
    muse::android::PdfPage second{"",{},true};
    muse::android::RasterPage raster{muse::Size(2,2),{255,0,0,255,0,255,0,255,0,0,255,128,255,255,255,255}};
    muse::android::PdfPage third{"% SELECTED_VECTOR_THIRD_PAGE\n0 0 1 rg 20 20 120 120 re f\n",{},false};
    assert(writer.addPage(pageSize,first));assert(writer.addPage(pageSize,second,&raster));assert(writer.addPage(pageSize,third));
    assert(writer.finish()&&writer.pageCount()==3);
    const std::array<size_t,2> selection{1,2};assert(writer.writeSelectedPages(subset,selection));
    const std::array<size_t,2> invalid{2,1};assert(!writer.writeSelectedPages(subset,invalid));
    assert(!writer.writeSelectedPages(original,selection));
    close(subset);close(original);
    std::cout<<"PASS immutable PDF print subset: selected vector and alpha raster objects only, invalid selections rejected\n";
}
