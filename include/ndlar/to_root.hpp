#pragma once

#include <memory>
#include <string>

#include "ndlar/hdf5/types.hpp"

class TFile;
class TTree;

namespace ndlar
{

// Writes events to a ROOT file, in the format LArRecoND expects.
class RootWriter
{
public:
    RootWriter(const std::string &output_filename, bool has_mc);
    ~RootWriter();

    // Add one event to the tree. The event is moved from, so use std::move if
    // it is still needed afterwards.
    void Fill(hdf5::EventProducts ev, int run, int subrun);

    // Write the tree to disk.
    void Write();

private:
    std::unique_ptr<TFile> file_;
    TTree *tree_ = nullptr; // Owned by file_.

    // The branches point at these.
    hdf5::EventProducts ev_;
    int run_ = 0, subrun_ = 0, nhits_ = 0;
};

} // namespace ndlar
