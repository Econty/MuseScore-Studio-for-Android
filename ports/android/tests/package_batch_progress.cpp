// SPDX-License-Identifier: GPL-3.0-only
#include "../app/package_batch_progress.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main() {
    const PackageId a{PackageKind::Language,size_t(InterfaceLanguage::Russian)};
    const PackageId b{PackageKind::Sound,0};
    const auto sizeA=packageSpec(a)->bytes,sizeB=packageSpec(b)->bytes;
    assert(sizeA!=sizeB);
    const std::array plan{a,b,a}; // duplicate must not inflate denominator
    PackageBatchProgress batch;
    batch.begin(plan);
    assert(batch.totals().packages==2&&batch.totals().bytes==sizeA+sizeB);
    const auto total=sizeA+sizeB;
    auto snap=[&](uint64_t ba,uint64_t bb,PackagePhase pa,PackagePhase pb,PackageStatus sb=PackageStatus::Running) {
        batch.update(std::array{PackageProgress{a,sizeA,ba,pa,pa==PackagePhase::Installed?PackageStatus::Ready:PackageStatus::Running},
                               PackageProgress{b,sizeB,bb,pb,sb}});
    };
    snap(sizeA,sizeB/4,PackagePhase::Installed,PackagePhase::Downloading);
    const auto received=sizeA+sizeB/4;
    assert(batch.totals().received==received&&batch.totals().installed==1);
    assert(batch.totals().percent()==received*100/total);
    snap(sizeA,sizeB/4,PackagePhase::Installed,PackagePhase::Paused,PackageStatus::Cancelled);
    assert(batch.canResume(std::array{b}));
    assert(!batch.canResume(std::array{a,b}));
    batch.update(std::array{PackageProgress{b,sizeB,sizeB/4,PackagePhase::Queued,PackageStatus::Running}});
    assert(batch.totals().bytes==total&&batch.totals().received==received); // no restart jump
    batch.update(std::array{PackageProgress{b,sizeB,sizeB/2,PackagePhase::Downloading,PackageStatus::Running}});
    assert(batch.totals().received==sizeA+sizeB/2);
    batch.update(std::array{PackageProgress{b,sizeB,0,PackagePhase::Downloading,PackageStatus::Running}});
    assert(batch.totals().received==sizeA); // server reset - report actual bytes
    batch.update(std::array{PackageProgress{b,sizeB,sizeB,PackagePhase::Verifying,PackageStatus::Running}});
    assert(batch.totals().percent()==100&&batch.totals().installed==1);
    batch.update(std::array{PackageProgress{b,sizeB,0,PackagePhase::Failed,PackageStatus::IntegrityError}});
    assert(batch.totals().received==sizeA);
    batch.update(std::array{PackageProgress{b,sizeB,sizeB+100,PackagePhase::Installed,PackageStatus::Ready}});
    assert(batch.totals().received==total&&batch.totals().verified==total&&batch.totals().installed==2);
    assert(batch.totals().fraction()==1.&&batch.totals().percent()==100&&!batch.canResume(std::array{b}));
    batch.begin(std::array{b});
    assert(batch.totals().bytes==sizeB&&batch.totals().received==0&&batch.totals().packages==1);
    std::cout<<"Package aggregate: weighted unequal byte sizes, dedup, pause/resume, retries, verified counts, selection reset PASS\n";
}
