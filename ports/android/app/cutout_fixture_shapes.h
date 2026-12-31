// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Synthetic contour geometry for Linux/geometry tests only. Real Android
// obtains its own display-coordinate Path, it never guesses these shapes.
#include <cmath>
#include <string_view>
#include "cutout_flow.h"
namespace muse::android {
inline std::vector<RectF> polygonCutoutBands(const std::vector<PointF>& polygon,const RectF& limits,double step=2.)
{
    std::vector<RectF> result;
    if(polygon.size()<3||!limits.isValid()||step<=0.)return result;
    for(double top=limits.top();top<limits.bottom();top+=step){
        const double bottom=std::min(top+step,limits.bottom());
        double l=limits.right(),r=limits.left();
        auto include=[&](double x){l=std::min(l,x);r=std::max(r,x);};
        for(size_t i=0;i<polygon.size();++i){
            const auto a=polygon[i],b=polygon[(i+1)%polygon.size()];
            if(a.y()>=top&&a.y()<=bottom)include(a.x());
            if(a.y()!=b.y())for(double y:{top,bottom}){
                const auto t=(y-a.y())/(b.y()-a.y());
                if(t>=0.&&t<=1.)include(a.x()+t*(b.x()-a.x()));
            }
        }
        l=std::max(limits.left(),std::floor(l));r=std::min(limits.right(),std::ceil(r));
        if(r>l)result.emplace_back(l,top,r-l,bottom-top);
    }
    return result;
}
inline std::vector<RectF> fixtureCutoutContour(std::string_view shape,std::string_view edge,const RectF& rect)
{
    constexpr double pi=3.14159265358979323846;
    std::vector<std::vector<PointF>> polygons;
    auto oval=[&](double cx,double cy,double rx,double ry,double straight=0.){
        std::vector<PointF> points;
        // Circumscribed sampled ellipse/capsule, conservative at each chord.
        for(int i=0;i<96;++i){
            const double a=2.*pi*i/96.,c=std::cos(a),s=std::sin(a);
            points.emplace_back(cx+(c>=0?straight:-straight)+rx*c,cy+ry*s);
        }
        polygons.push_back(std::move(points));
    };
    if(shape=="circle"){
        const double diameter=.86*std::min(rect.width(),rect.height());
        const bool side=edge=="left"||edge=="right";
        oval(.5,.5,diameter/(2.*(side?rect.height():rect.width())),diameter/(2.*(side?rect.width():rect.height())));
    }
    else if(shape=="island")oval(.5,.55,.19,.40,.29);
    else if(shape=="dual"){oval(.24,.50,.19,.39);oval(.76,.50,.19,.39);}
    else if(shape=="teardrop"){
        // Broad attachment at the bezel tapering into a round drop.
        polygons.push_back({{.08,0.},{.92,0.},{.77,.18},{.70,.40},{.68,.60},{.61,.82},{.5,.90},{.39,.82},{.32,.60},{.30,.40},{.23,.18}});
    }else if(shape=="notch"){
        polygons.push_back({{.01,0.},{.99,0.},{.91,.15},{.88,.65},{.82,.82},{.70,.90},{.30,.90},{.18,.82},{.12,.65},{.09,.15}});
    }else return {rect};
    std::vector<RectF> result;
    for(auto& poly:polygons){
        for(auto& p:poly){
            double x=p.x(),y=p.y();
            if(edge=="bottom")y=1.-y;
            else if(edge=="left"){x=p.y();y=p.x();}
            else if(edge=="right"){x=1.-p.y();y=p.x();}
            p=PointF(rect.left()+x*rect.width(),rect.top()+y*rect.height());
        }
        auto bands=polygonCutoutBands(poly,rect);
        result.insert(result.end(),bands.begin(),bands.end());
    }
    return result;
}
}
