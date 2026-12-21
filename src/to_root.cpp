#include <stdexcept>
#include <utility>

#include <TFile.h>
#include <TTree.h>

#include "ndlar_io/to_root.hpp"

namespace ndlar_io
{

RootWriter::RootWriter(const std::string &output_filename, bool has_mc)
{
    file_ = std::make_unique<TFile>(output_filename.c_str(), "RECREATE");

    if (file_->IsZombie())
        throw std::runtime_error("Failed to create ROOT file: " + output_filename);

    tree_ = new TTree("events", "events");
    tree_->SetAutoFlush(100);

    // To add a branch: add it to EventProducts, fill it in interface.cpp or truth.cpp, and
    // add one line here.

    // Basic Event Info
    tree_->Branch("run", &run_);
    tree_->Branch("subrun", &subrun_);
    tree_->Branch("event", &ev_.info.event_id);
    tree_->Branch("event_start_t", &ev_.info.event_start_t);
    tree_->Branch("event_end_t", &ev_.info.event_end_t);
    tree_->Branch("triggers", &ev_.info.trigger_id);
    tree_->Branch("unix_ts", &ev_.info.unix_ts);
    tree_->Branch("unix_ts_usec", &ev_.info.unix_ts_usec);
    tree_->Branch("nhits", &nhits_);

    // Hit-level Variables
    tree_->Branch("x", &ev_.hits.x);
    tree_->Branch("y", &ev_.hits.y);
    tree_->Branch("z", &ev_.hits.z);
    tree_->Branch("ts", &ev_.hits.ts);
    tree_->Branch("E", &ev_.hits.E);
    tree_->Branch("charge", &ev_.hits.charge);
    tree_->Branch("io_group", &ev_.hits.io_group);
    tree_->Branch("io_channel", &ev_.hits.io_channel);
    tree_->Branch("chip_id", &ev_.hits.chip_id);
    tree_->Branch("channel_id", &ev_.hits.channel_id);

    // Everything below is MC-only.
    if (!has_mc)
        return;

    tree_->Branch("hit_pdg", &ev_.hit_truth.pdg);
    tree_->Branch("hit_segmentID", &ev_.hit_truth.segmentID);
    tree_->Branch("hit_particleID", &ev_.hit_truth.particleID);
    tree_->Branch("hit_particleIDLocal", &ev_.hit_truth.particleIDLocal);
    tree_->Branch("hit_vertexID", &ev_.hit_truth.vertexID);
    tree_->Branch("hit_packetFrac", &ev_.hit_truth.packetFrac);

    tree_->Branch("mcp_px", &ev_.particles.px);
    tree_->Branch("mcp_py", &ev_.particles.py);
    tree_->Branch("mcp_pz", &ev_.particles.pz);
    tree_->Branch("mcp_energy", &ev_.particles.energy);
    tree_->Branch("mcp_startx", &ev_.particles.startx);
    tree_->Branch("mcp_starty", &ev_.particles.starty);
    tree_->Branch("mcp_startz", &ev_.particles.startz);
    tree_->Branch("mcp_endx", &ev_.particles.endx);
    tree_->Branch("mcp_endy", &ev_.particles.endy);
    tree_->Branch("mcp_endz", &ev_.particles.endz);
    tree_->Branch("mcp_id", &ev_.particles.id);
    tree_->Branch("mcp_idLocal", &ev_.particles.idLocal);
    tree_->Branch("mcp_nuid", &ev_.particles.nuid);
    tree_->Branch("mcp_vertex_id", &ev_.particles.nuid); // Same values as mcp_nuid.
    tree_->Branch("mcp_mother", &ev_.particles.mother);
    tree_->Branch("mcp_pdg", &ev_.particles.pdg);

    tree_->Branch("nuvtxx", &ev_.interactions.vtxx);
    tree_->Branch("nuvtxy", &ev_.interactions.vtxy);
    tree_->Branch("nuvtxz", &ev_.interactions.vtxz);
    tree_->Branch("nupx", &ev_.interactions.px);
    tree_->Branch("nupy", &ev_.interactions.py);
    tree_->Branch("nupz", &ev_.interactions.pz);
    tree_->Branch("nue", &ev_.interactions.energy);
    tree_->Branch("nuID", &ev_.interactions.id);
    tree_->Branch("vertex_id", &ev_.interactions.id); // Same values as nuID.
    tree_->Branch("nuPDG", &ev_.interactions.pdg);
    tree_->Branch("mode", &ev_.interactions.mode);
    tree_->Branch("ccnc", &ev_.interactions.ccnc);
}

RootWriter::~RootWriter() = default;

void RootWriter::Fill(EventProducts ev, int run, int subrun)
{
    ev_ = std::move(ev);
    run_ = run;
    subrun_ = subrun;
    nhits_ = static_cast<int>(ev_.hits.size());
    tree_->Fill();
}

void RootWriter::Write()
{
    file_->cd();
    tree_->Write();
}

} // namespace ndlar_io
