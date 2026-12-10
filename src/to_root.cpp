#include <stdexcept>

#include <TFile.h>
#include <TTree.h>

#include "ndlar/to_root.hpp"

namespace ndlar
{

RootWriter::RootWriter(const std::string &output_filename, bool has_mc)
{
    file_ = std::make_unique<TFile>(output_filename.c_str(), "RECREATE");

    if (file_->IsZombie())
        throw std::runtime_error("Failed to create ROOT file: " + output_filename);

    tree_ = new TTree("events", "events");
    tree_->SetAutoFlush(100);

    // To add a branch: add it to EventProducts, fill it in interface.cpp, and
    // add one line here.

    // Basic Event Info
    tree_->Branch("run", &run_);
    tree_->Branch("subrun", &subrun_);
    tree_->Branch("event", &ev_.event_id);
    tree_->Branch("event_start_t", &ev_.event_start_t);
    tree_->Branch("event_end_t", &ev_.event_end_t);
    tree_->Branch("triggers", &ev_.trigger_id);
    tree_->Branch("unix_ts", &ev_.unix_ts);
    tree_->Branch("unix_ts_usec", &ev_.unix_ts_usec);
    tree_->Branch("nhits", &nhits_);

    // Hit-level Variables
    tree_->Branch("x", &ev_.hit_x);
    tree_->Branch("y", &ev_.hit_y);
    tree_->Branch("z", &ev_.hit_z);
    tree_->Branch("ts", &ev_.hit_ts);
    tree_->Branch("E", &ev_.hit_E);
    tree_->Branch("charge", &ev_.hit_charge);
    tree_->Branch("io_group", &ev_.hit_io_group);
    tree_->Branch("io_channel", &ev_.hit_io_channel);
    tree_->Branch("chip_id", &ev_.hit_chip_id);
    tree_->Branch("channel_id", &ev_.hit_channel_id);

    // Everything below is MC-only.
    if (!has_mc)
        return;

    tree_->Branch("hit_pdg", &ev_.hit_pdg);
    tree_->Branch("hit_segmentID", &ev_.hit_segmentID);
    tree_->Branch("hit_particleID", &ev_.hit_particleID);
    tree_->Branch("hit_particleIDLocal", &ev_.hit_particleIDLocal);
    tree_->Branch("hit_vertexID", &ev_.hit_vertexID);
    tree_->Branch("hit_packetFrac", &ev_.hit_packetFrac);

    tree_->Branch("mcp_px", &ev_.mcp_px);
    tree_->Branch("mcp_py", &ev_.mcp_py);
    tree_->Branch("mcp_pz", &ev_.mcp_pz);
    tree_->Branch("mcp_energy", &ev_.mcp_energy);
    tree_->Branch("mcp_startx", &ev_.mcp_startx);
    tree_->Branch("mcp_starty", &ev_.mcp_starty);
    tree_->Branch("mcp_startz", &ev_.mcp_startz);
    tree_->Branch("mcp_endx", &ev_.mcp_endx);
    tree_->Branch("mcp_endy", &ev_.mcp_endy);
    tree_->Branch("mcp_endz", &ev_.mcp_endz);
    tree_->Branch("mcp_id", &ev_.mcp_id);
    tree_->Branch("mcp_idLocal", &ev_.mcp_idLocal);
    tree_->Branch("mcp_nuid", &ev_.mcp_nuid);
    tree_->Branch("mcp_vertex_id", &ev_.mcp_nuid); // Same values as mcp_nuid.
    tree_->Branch("mcp_mother", &ev_.mcp_mother);
    tree_->Branch("mcp_pdg", &ev_.mcp_pdg);

    tree_->Branch("nuvtxx", &ev_.nuvtxx);
    tree_->Branch("nuvtxy", &ev_.nuvtxy);
    tree_->Branch("nuvtxz", &ev_.nuvtxz);
    tree_->Branch("nupx", &ev_.nupx);
    tree_->Branch("nupy", &ev_.nupy);
    tree_->Branch("nupz", &ev_.nupz);
    tree_->Branch("nue", &ev_.nue);
    tree_->Branch("nuID", &ev_.nuID);
    tree_->Branch("vertex_id", &ev_.nuID); // Same values as nuID.
    tree_->Branch("nuPDG", &ev_.nuPDG);
    tree_->Branch("mode", &ev_.mode);
    tree_->Branch("ccnc", &ev_.ccnc);
}

RootWriter::~RootWriter() = default;

void RootWriter::Fill(const hdf5::EventProducts &ev, int run, int subrun)
{
    ev_ = ev;
    run_ = run;
    subrun_ = subrun;
    nhits_ = static_cast<int>(ev.hit_x.size());
    tree_->Fill();
}

void RootWriter::Write()
{
    file_->cd();
    tree_->Write();
}

} // namespace ndlar
