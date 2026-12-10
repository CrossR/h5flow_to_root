
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>

#include "hep_evd.h"
#include <highfive/H5File.hpp>

#include "ndlar/common.hpp"
#include "ndlar/geometry.hpp"
#include "ndlar/hdf5/collector.hpp"
#include "ndlar/hdf5/paths.hpp"
#include "ndlar/hdf5/readers.hpp"
#include "ndlar/reader_app.hpp"

#if defined(ROOT_FOUND)
#include "ndlar/to_root.hpp"
#endif

// Include the LZF registration header from the submodule
extern "C"
{
    int register_lzf(void);
}

struct CLIArgs
{
    std::string h5flow_file = "";
    ndlar::hdf5::paths::HitType hit_type = ndlar::hdf5::paths::HitType::Prompt;
    bool has_mc = true;
    bool display = false;
    std::string output_path = "event_products.root";
};

void print_usage(const char *prog_name)
{
    std::cerr << "Usage: " << prog_name << " <h5flow_file.hdf5> [hit_type]" << std::endl;
    std::cerr << "Options:" << std::endl;
    std::cerr << "  <h5flow_file.hdf5> : Path to the HDF5 file containing the event data." << std::endl;
    std::cerr << "  --hit-type         : Optional. Specify the hit type to read. Valid options are:" << std::endl;
    std::cerr << "                       prompt (default), merged, final" << std::endl;
    std::cerr << "  --data             : Optional. Specify if the data is real (not MC). Default is MC." << std::endl;
    std::cerr << "  --output           : Optional. Specify the output ROOT file path. Default is 'event_products.root'." << std::endl;
    std::cerr << "  --display          : Optional. Also show each event in the HepEVD event display." << std::endl;
}

// Returns nothing if the help message was asked for.
std::optional<CLIArgs> parse_cli_args(int argc, char **argv)
{
    CLIArgs args;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];

        // The value following an option, such as the path after --output.
        const auto value = [&]() -> std::string
        {
            if (i + 1 >= argc)
                throw std::invalid_argument(arg + " needs a value");
            return argv[++i];
        };

        if (arg == "-h" || arg == "--help")
        {
            return std::nullopt;
        }
        else if (!arg.empty() && arg[0] != '-' && args.h5flow_file.empty())
        {
            args.h5flow_file = arg;
        }
        else if (arg == "--hit-type")
        {
            const std::string hit_type_arg = value();

            if (hit_type_arg == "prompt")
                args.hit_type = ndlar::hdf5::paths::HitType::Prompt;
            else if (hit_type_arg == "merged")
                args.hit_type = ndlar::hdf5::paths::HitType::Merged;
            else if (hit_type_arg == "final")
                args.hit_type = ndlar::hdf5::paths::HitType::Final;
            else
                throw std::invalid_argument("Invalid hit type argument: " + hit_type_arg);
        }
        else if (arg == "--data")
        {
            args.has_mc = false;
        }
        else if (arg == "--display")
        {
            args.display = true;
        }
        else if (arg == "--output")
        {
            args.output_path = value();
        }
        else
        {
            throw std::invalid_argument("Unexpected argument: " + arg);
        }
    }

    if (args.h5flow_file.empty())
        throw std::invalid_argument("Missing required argument: <h5flow_file.hdf5>");

    return args;
}

int ndlar::run_reader_app(int argc, char **argv)
{

    // Register the LZF filter first, before anything else.
    // Needed for 2x2 data and likely other bits of real data.
    if (register_lzf() < 0)
    {
        std::cerr << "Failed to register HDF5 LZF filter!" << std::endl;
        return 1;
    }

    std::optional<CLIArgs> parsed_args;
    try
    {
        parsed_args = parse_cli_args(argc, argv);
    }
    catch (const std::invalid_argument &err)
    {
        std::cerr << "Error: " << err.what() << std::endl;
        print_usage(argv[0]);
        return 1;
    }

    if (!parsed_args)
    {
        print_usage(argv[0]);
        return 0;
    }

    const CLIArgs &args = *parsed_args;

    const auto file_path = args.h5flow_file;
    const auto hit_type = args.hit_type;
    const auto has_mc = args.has_mc;

    const auto geometry = ndlar::get_ndlar_geometry();
    auto server = std::make_unique<HepEVD::HepEVDServer>(geometry);

#if defined(ROOT_FOUND)
    std::cout << "ROOT found. Writing event products to ROOT file '" << args.output_path << "'." << std::endl;
    auto root_writer = std::make_unique<ndlar::RootWriter>(args.output_path, args.has_mc);
#endif

    try
    {
        HighFive::File file(file_path, HighFive::File::ReadOnly);

        ndlar::hdf5::StreamingContext ctx;
        ndlar::hdf5::initialize_streaming_context(file, ctx, hit_type, has_mc);

        if (!ctx.is_setup())
        {
            std::cerr << "Warning: File is missing required datasets for the requested configuration. Skipping..." << std::endl;
            return 1;
        }

        const ndlar::hdf5::paths::PathResolver resolver(hit_type);

        const size_t num_events = ctx.events.size();

        // Set the interval which debug prints should be shown...
        // Every event? Every 10/100/1000?
        int info_interval = 1;

        if (num_events > 10000)
            info_interval = 1000;
        else if (num_events > 1000)
            info_interval = 100;
        else if (num_events > 100)
            info_interval = 10;

        for (size_t i = 0; i < num_events; ++i)
        {
            // Grab all the products for the current event.
            auto ev = ndlar::hdf5::collect_event_products_stream(ctx, i);

#if defined(ROOT_FOUND)
            // Fill the ROOT tree with the collected event products.
            root_writer->Fill(ev, 0, 0, i);
#endif

            // Print some debug info about the event products we just collected.
            if (i % info_interval == 0)
            {
                if (has_mc)
                    ndlar::hdf5::print_debug_matches(ev);

                std::cout << "Event " << i << ": trigger=" << ev.trigger_id << ", hits=" << ev.hit_x.size()
                          << ", matched_values=" << ev.hit_pdg.size() << ", spill=" << ev.spill_id << ", traj=" << ev.mcp_id.size()
                          << ", nu_vtx=" << ev.nuID.size() << std::endl;
            }

            if (!args.display)
                continue;

            // INFO: Since this is just an MVP...just run HepEVD, not full Pandora reco.
            HepEVD::Hits evd_hits;
            HepEVD::MCHits evd_mc_hits;
            for (size_t j = 0; j < ev.hit_x.size(); ++j)
            {
                evd_hits.emplace_back(HepEVD::Hit({ev.hit_x[j], ev.hit_y[j], ev.hit_z[j]}, ev.hit_E[j]));

                int best_pdg = 0;
                if (ev.hit_pdg[j].empty())
                    continue; // No matches for this hit, skip it.

                // Find the match with the highest packet fraction
                size_t best_idx = 0;
                float max_frac = -1.0f;
                for (size_t m = 0; m < ev.hit_packetFrac[j].size(); ++m)
                {
                    if (ev.hit_packetFrac[j][m] > max_frac)
                    {
                        max_frac = ev.hit_packetFrac[j][m];
                        best_idx = m;
                    }
                }
                best_pdg = ev.hit_pdg[j][best_idx];

                evd_mc_hits.push_back(HepEVD::MCHit({ev.hit_x[j], ev.hit_y[j], ev.hit_z[j]}, best_pdg, ev.hit_E[j]));
            }

            server->addHits(evd_hits);
            server->addMCHits(evd_mc_hits);

            server->startServer();
            server->resetServer();
        }

        const double n = num_events > 0 ? static_cast<double>(num_events) : 1.0;
        std::cout << "-------------------------------------------" << std::endl;

#if defined(ROOT_FOUND)
        std::cout << "Writing event products to ROOT file '" << args.output_path << "'." << std::endl;
        root_writer->Write();
        std::cout << "ROOT file write complete." << std::endl;
#endif
    }
    catch (const HighFive::Exception &err)
    {
        std::cerr << "HDF5 Error: " << err.what() << std::endl;
        return 1;
    }
    catch (const std::exception &err)
    {
        std::cerr << "Runtime error: " << err.what() << std::endl;
        return 1;
    }

    return 0;
}
