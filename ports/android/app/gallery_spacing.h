// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
namespace muse::android {
struct GallerySpacing {
    double inset,columnGap,rowGap;
    double contentHeight(std::size_t rows,double cardHeight) const
    {return 2.*inset+(rows?rows*cardHeight+(rows-1)*rowGap:0.);}
};
// A balanced 16dp physical outer margin leaves room for the existing
// 15dp scrollbar hit rail. Neighboring thumbnails retain more breathing
// room on wide screens; the left, right, top and trailing margins match.
inline constexpr GallerySpacing gallerySpacing(bool compact){const double g=compact?20.:24.;return {16.,g,g};}
inline constexpr GallerySpacing galleryListSpacing(bool compact){return {8.,compact?14.:24.,5.};}
inline constexpr double scoreGalleryPaperPadding=4.;
inline constexpr double learningCaptionHeight=63.;
// The score paper is inset inside its selection surface. Subtract the pad
// from outside margins and twice from gaps. Vertically the same physical
// gap follows the title/date block, rather than overlapping the caption.
inline constexpr GallerySpacing scoreGallerySpacing(bool compact){
    const auto s=gallerySpacing(compact);
    return {s.inset-scoreGalleryPaperPadding,s.columnGap-2.*scoreGalleryPaperPadding,s.rowGap-2.*scoreGalleryPaperPadding};
}
inline constexpr double galleryContentWidth(double viewportWidth,GallerySpacing spacing,double separateRail)
{return viewportWidth-2.*spacing.inset-separateRail>1.?viewportWidth-2.*spacing.inset-separateRail:1.;}
}
